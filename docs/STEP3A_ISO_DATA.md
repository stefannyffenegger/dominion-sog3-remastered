# Step 3a: the game logic without the original's code

Today our `ISO.R32` is a shell around the original game logic (`ISO_orig.dll`, see `src/iso/hooks.c`). Every function we have rewritten is switched in by patching a jump over the original's copy. The original's data stays the single copy everyone uses. Step 3a removes the original's code from the picture, as was already done for the engine (`src/rtlib/orig.h`, `src/rtlib/main.c`):

* the original file is only mapped as data, and none of its code runs;
* its constants and strings (`.rdata`, and the initial values in `.data`) are read from that mapping;
* its variables live in our own copy of its `.data` section.

The original file comes from the player's own discs, so reading it as data is fine. Copying its contents into our own format can wait for the 64-bit work.

## Where we stand (measured 2026-11-30)

* Every function the game can reach is ours. The one left, 0x10060cfd, stores the module handle and is called by the original's C start-up.
* Our code still reaches into the original in five ways:

| What | Count | What happens to it |
|---|---|---|
| `ORIG(...)` calls to functions we have ported (they reach ours through the jump patch) | 450 distinct targets | become direct calls |
| `ORIG(...)` calls into the original's C library (string, memory, `rand`, `qsort`, math, files, threads) | about 75 names | our own copies, with the same results |
| `ORIG(...)` calls through the original's import stubs (engine sprites, DirectPlay, bitmap fonts) | about 65 names | direct imports of our modules |
| `ORIG_PTR` of a function address handed out as a callback | 21 | our function's address |
| function addresses stored in the original's data, such as handler tables (from its relocation table) | 1,535 slots, 235 functions | rewritten at start-up: 123 point to functions we have ported, 112 into the C library's own tables |

* Globals: 287 different `G()` addresses and 666 `ORIG_PTR` addresses, from 0x10113054 to 0x1018b7a8. They all lie in `.rdata` (0x10113000, 16 KB) or `.data` (0x10118000, 0x46800 bytes including the uninitialized part).

## The plan

### A. Preparation, while the shell still works

Each of these steps can be tested with the usual rounds, against the original inside the shell.

1. **Direct calls.** A script replaces each `ORIG` macro that names a ported function with that function's prototype, from its header. This changes no behaviour, because the call already ends up in our code today. The same goes for the 21 callback addresses.
2. **Our own C library pieces.** These must give exactly the original's results, because the game's outcome depends on them:
   * **`rand`/`srand`:** the MSVC formula, with one shared state;
   * **`qsort`:** the MSVC algorithm itself. It is not a stable sort, so equal elements must end up in the same order as in the original;
   * **math:** `sqrt`, `sin`, `cos`, `atan2`, `asin`, `acos`, `ceil`, `floor` and `hypot` through the same x87 instructions as the original's library. Each one is checked against its assembly;
   * **strings, memory, `time`, `strtok` (it keeps its own state), files, `sprintf`:** the formats checked so far are integer only; the rest still need checking;
   * **threads:** `_beginthread`, for the network thread;
   * **`malloc`/`free`:** one allocator, after checking that no block crosses between modules.
3. **Direct imports** of `Rtlib32.dll`, `BmpFont.r32` and `NETPLAY.R32` instead of the original's import stubs. These modules are all ours already.

After step 3 no `ORIG(...)` call is left. A check (added to `tools/iso/convcheck.py` or a new tool) keeps it that way.

**Status of stage A (2026-12-01, not committed yet):**
* **Step 1, direct calls:**
  * the 962 calls to ported functions now call our functions directly;
  * 101 call sites where caller and callee disagreed on a type now use the real prototypes. A few callers passed an extra argument that no original reads; it was dropped. The debug print stubs are unprototyped;
  * code addresses used as values (callbacks, timers, handler tables, the state log's tick) go through `FN()` in `orig.h`, which still gives the original's address.
* **Reference runs:** the single-player references used `DOMINION_ISO_ORIGINAL=all,-IsoDisplayLoop`, only because our display loop drove the virtual clock. With direct calls, that loop would have run our code inside the "original" runs. Now an entry stub on the original `IsoDisplayLoop` advances the clock (`clock_original_frames` in `statelog.c`), so the references run with `all`, wholly original. The multiplayer "o" side already used `all`. Partial `DOMINION_ISO_ORIGINAL=<name>` bisecting now only affects callers outside our code.
* **Step 2, the C library:** `crt.c` (with `minicrt.c` for the memory functions) replaces the 44 library functions with the original's behaviour:
  * `rand` keeps its state per thread, starting at 1;
  * `qsort` is MSVC 6's algorithm;
  * the math functions are the same x87 instructions under the same control words;
  * files use text mode with 20 slots.
  
  `crtcheck.c` (`DOMINION_ISO_CRTCHECK=<file>`) runs ours and the original's side by side at start-up and logs every difference.
* **Step 3, imports:** the 61 calls through the original's import stubs now go through our own import table entries (`imports_*.def`, `imports.h`), for the engine, `NETPLAY.R32`, `BmpFont.r32` and `WAVEPLAY.R32` (by name).
* **The state log's scripted orders** (moves, builds, sales and so on) must reach the original's code in an original reference run. So they go through `FN()` too, not through direct calls. Round 33 showed why: with direct calls, the all-original run executed our code, with our own random-number state, and left the references at tick 50. Five older calls in the state log (`start_build`, `build_place`, `save_game`, `save_close`, `IsoSelectGroup`) were always ours; the single-player check doesn't use them.
* **Tests:** rounds 32 and 33 (step 1, then the whole of stage A), and the C library check with 0 differences.
* **What's left:** the only code addresses of the original our code still touches are the state log's patches for original reference runs.

### B. The switch, in one change

4. **Map `ISO_orig.dll` as data:** `LoadLibraryEx` with `DONT_RESOLVE_DLL_REFERENCES` maps and relocates it, but resolves no imports and runs no entry point. Then make its `.text` non-executable, so a stray jump into the original faults at once instead of running quietly.
5. **Use its `.data` in place:** the mapped `.data` is writable (copy-on-write) and already relocated. So `G()` and `ORIG_PTR` stay as they are, and the pointers between the original's data and its tables stay valid. (The engine copied its data section instead; for ISO, in place needs no pointer retargeting.)
6. **Rewrite the code addresses** stored in `.data` and `.rdata`, found through the original's relocation table: 1,535 slots holding 235 functions.
   * The 123 ported functions get our function, looked up in the same table as `FN()`.
   * The 112 addresses inside the C library are left; the non-executable `.text` would catch a call to one.
7. **`FN(addr)`** looks up our function in a table sorted by original address, the former hook list (`ported.h`).
8. **Exports:** `iso.def` exports our functions under the same 325 names and numbers, instead of forwarding them to `ISO_orig.dll`.
9. **Start-up:** `DllMain` maps the original, rewrites the addresses, and sets the module handle the original's entry point stored (0x1017c580). No patching, and no load-time dependency on `ISO_orig.dll`.
10. **The shell stays as a second build, `ISO_shell.r32`, only for tests.** The reference runs need the original's code with our state log and clock. Our engine loads the game logic module by the script's name (`ISO` → `ISO.r32`, `rt_plugin.c`). When `DOMINION_ISO_ORIGINAL` is set and `ISO_shell.r32` is in the game folder, it loads that instead. The test scripts stay as they are.

**Status of stage B (2026-12-01): done, tagged v0.9.0.** Round 34 passed (single player, the six two-player scenarios both ways, the base test), and so did a fresh save check: our save, loaded by the original, played like the original's own save to the end (tick 3,757).
* The two modules are built from one object library: `ISO.R32` (`native.c`, `iso_native.def`, generated by `tools/iso/mkdef.py`) and the test-only `ISO_shell.R32` (`hooks.c`, `crtcheck.c`, `iso.def`).
* At start-up `ISO.R32` rewrites 1,380 stored function addresses and leaves 157 (the C library's own tables). It sets the 53-bit x87 precision, which the original's start-up set through its `_fpmath` (`__setdefaultprecision`). The original's only other start-up work was the C library's file table and the module handle.
* Its exports are the original's 325 names and ordinals.
* A first single-player run matched the references up to tick 1001, with no call to a missing rewrite and no fault, although the original's code is not executable. An all-original run went through the shell as intended.

### C. Tests

* Every regular round, with the new build as "ours" and the shell as the original.
* A run with the original's code pages non-executable (step 4) through every scenario. This proves that none of the original's code runs.
* Saved games across builds: a save from the shell loaded by the new build, and the other way round.

## Risks

* **The C library's exact behaviour** (`qsort` order, `rand`, float rounding in the math functions). A difference here changes the game without crashing. The rounds against the shell catch it, which is why step 2 comes before the switch.
* **Function addresses stored while the game runs** (in the game state, not in `.data`), from code that took an `ORIG_PTR` of a function. `FN()` covers the ones we know of, and the non-executable code pages catch any we missed.
* **Memory freed by a different allocator** than the one that made it: checked in step 2.

## After 3a

* `dominion.exe` is still the original, and everything is still a 32-bit Windows program, so Linux still needs Wine.
* **Step 3b:** our own executable on SDL3, replacing `dominion.exe` and the remaining Windows calls (window, drawing, input, sound, files, network). Then a native Linux build, later 64-bit.
* **Installers** for Linux and Windows. Each reads the player's discs or disc images, unpacks the game's data, installs our program, and rips the CD music from physical discs.
