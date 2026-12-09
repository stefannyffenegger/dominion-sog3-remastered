# Step 3c: 64-bit

Status (2026-12-08): the 64-bit Linux build runs; verification in progress (see "Findings").

## The problem

Our code addresses the original's structures by offset (`I(type, off)` on the game state,
`P(type, p, off)` on a record, `G(type, addr)` on the original's globals), and many of their
fields are pointers, 4 bytes wide. The original's own data sections (`ISO_orig.dll`,
`Rtlib32_orig.dll`, read from the player's discs) are used in place as the globals, and
they are full of such 4-byte pointers too, to strings, tables and (rewritten) our functions.

On a 64-bit build a pointer is 8 bytes. The compiler doesn't notice the problem: an access
like `I(uint8_t *, 0x1934)` compiles, but reads 8 bytes where the field holds 4. A 64-bit
syntax pass (2026-12-08) found only 17 pointer/integer size casts; the real inventory is
the about 3,200 accesses with a pointer type (`I(T *, ...)`, `P(T *, ...)`, `G(T *, ...)`),
plus the named structures with pointer members, which the code's layout asserts already
stop (`ResFile`, `Movie`, `WavePacker`, `WaveUnpacker`, `DisplayDD`, `PlatMutex`).

## The approach: everything below 4 GB

The roadmap first said "name the structures and widen the pointers". That means new offsets
in about 18,000 field accesses, and it gives up the byte-for-byte layout that lets every
test compare our code with the original. Instead:

* **Keep every layout.** Pointer fields stay 4 bytes.
* **Keep everything a structure can point to below 4 GB:** the heap (all game and engine
  memory comes from `plat_heap_alloc` and `plat_mem_alloc_at`), the mapped original images,
  and our code and static data (a non-PIE executable, linked at its usual low address).
* **Read and write pointer fields as 32 bits:** the pointer-typed accesses become accessors
  that widen on reading and check on writing. On the 32-bit build they compile to the same
  code as today, so the 32-bit build stays the reference and every existing check stays valid.

Naming the structures stays worth doing, gradually and later (Phase 2), but it is no longer
a prerequisite.

## Steps

1. **A 64-bit build configuration** (`cmake/linux64.cmake`): `-m64`, keeping x87 floating
   point (`-mfpmath=387`) so results match the 32-bit builds and the original in lockstep,
   `-mms-bitfields`, non-PIE.
2. **Low memory:** `plat_heap_alloc` and `plat_mem_alloc_at` allocate below 4 GB (`mmap`
   with an address hint, checked); the image loader maps the originals there. Pointers to
   memory the C library or SDL owns must not be stored in game structures: such fields
   (windows, mutexes, sockets, files) get small handle tables.
3. **Pointer fields:** the pointer-typed `I`/`P`/`G` accesses become 32-bit accessors, by a
   script, with the compiler finding the writes (an accessor read is not an lvalue).
4. **Named structures with pointer members:** their pointer members become 32-bit fields
   through the same accessors; the layout asserts stay.
5. **ABI leftovers:** the 32-bit assembly (`dlist_call1`/`3`: plain C calls on 64-bit;
   `unit_walk`'s copies of the original's unset stack locals: find what they feed and make
   both builds agree; `rtlib/main.c`), `__stdcall`/`__cdecl` (ignored on x86-64), `long`
   (651 uses; 8 bytes on 64-bit Linux), the 17 size casts.
6. **Verify:** the whole test round on the 64-bit build: state checks against the original,
   two-player matches 64-bit against the original and against the 32-bit build, saves
   exchanged both ways.
7. **Windows 64-bit:** not done (user's decision, 2026-12-09). 64-bit Windows runs the 32-bit
   build, and the Windows build is per-module DLLs that are freestanding and 32-bit throughout
   (import names, `.def` decorations, entry points, assembly), so it would mean reworking how
   that build is put together. Linux 64-bit was released alone (v1.1.0). If a need appears
   (Windows dropping 32-bit programs), the plan worked out on 2026-12-08, for the SDL3 build:
   * **Below 4 GB:** the program and every module DLL at a fixed base below 4 GB
     (`--image-base`; x86-64 MinGW defaults are above it) with `--disable-dynamicbase` and
     `--disable-high-entropy-va`, so Windows' ASLR does not move them up. And the program
     linked without `--large-address-aware` (64-bit MinGW sets it by default): Windows then
     keeps the whole process below 2 GB, heaps, stacks and every DLL, which is what the
     Linux build had to build by hand (its own malloc, see the findings) and what the
     original's signed pointer reads need. The accessors' check (`ptr32_fail`) and the one in
     `plat_heap_alloc` stay as the guard. No 4-8 GB reservation is needed then: a wrapped
     offset lands above 4 GB, outside the process, and faults.
   * **x87 results:** MinGW on 64-bit Windows returns a `long double` through memory (a
     hidden pointer in `rcx`), still 80 bits, so `X87_FLOAT`/`X87_DOUBLE` keep the results
     unrounded. `crt.c`'s 64-bit assembly assumes the Linux convention (result in `st(0)`,
     arguments from `xmm0`): it needs a Windows form (arguments from `xmm1`/`xmm2`, the
     result stored through `rcx`). (Each function makes its own stack frame, so Windows'
     lack of a red zone does not matter.)
   * **`long`** is 4 bytes on 64-bit Windows, as in the original's layouts.
   * **Testing:** the Windows build under a 64-bit Wine prefix: the state check, the two
     matches against the original (the original side stays in the 32-bit prefix), saves.

## Findings (2026-12-08)

What the 64-bit build needed beyond the plan, in the order it was found. Each is a class of
problem, with the tool or rule that finds or fixes all of its cases.

* **Pointer fields read through casts, not accessors:** `*(T **)p`, `*(T *const *)p` and
  `((T **)p)[i]` (`tools/ptr32cast.py`, to `PTR32_AT`), local arrays of pointers (`T **x = I(T **, ...)`),
  the engine files' own accessors `S`, `F`, `C`, `HS` (to `SP`), and typedef chains the
  converter missed (`typedef HANDLE HLOCAL`: `tools/ptr32conv.py` now resolves them).
* **Named structures that overlay the original's memory** keep 4-byte pointer members
  (`PTR32_T`, read with `PTR32_GET`, set with `PTR32_INIT`) and a size assert: `RtDib`,
  `ResDib`, `RtGameInfo` (the engine interface), the path table (`Choke`), the AI's
  `Callback` and timers, `PathNode`, `RtArray`. Structures only our code reaches by field
  name (`ResFile`, `Movie`, ...) take the natural layout.
* **Resource handles** (`RtGetResource`) are arrays of 4-byte pointers: on 64-bit the
  handle is a `void *`, so the compiler finds every `[i]` (`tools/ptr32res.py`).
* **Stacks:** the game passes pointers to its locals in 4-byte values, so `main` switches to
  a stack below 4 GB (`main_native.c`) and our threads get low stacks, reused once a finished
  thread is joined (`plat_thread.c`). The heap: see the next point.
* **The heap (found in the first full round, 2026-12-09):** glibc's heap grows with `brk`, and
  the kernel starts that anywhere in the first gigabyte after a non-PIE program. When the start
  fell just below one of our low mappings (an original image at 256 MB, the low stacks from
  1 GB) the heap ran into it and malloc went on above 4 GB, so about one start in eight stopped
  in `ptr32_fail` (`plat_heap_alloc`, a cursor in `window_create`). The program now brings its
  own malloc (`src/launcher/lowmalloc.c`: Doug Lea's dlmalloc 2.8.6, MIT-0, on a range reserved
  from 272 MB to 1 GB), which the C library and every shared library use too. A first try at
  2 to 4 GB failed at once: some of the original's code reads a pointer as a signed number
  (`0xffffffff8...`), which never mattered on Windows, where a program's memory ends at 2 GB.
* **Offsets that wrap:** a "negative" offset computed in 32-bit unsigned arithmetic
  (`int + uint32_t`) wraps to the right address on 32-bit and lands 4 GB too high on
  64-bit. The accessors take their offset through `PTR32_OFF` (signed on 64-bit, nothing on
  32-bit); `tools/ptr32wrap_scan.py` lists the remaining pointer additions from GCC's SSA
  dump. The range 4-8 GB is reserved, so one that was missed faults at once. The scan missed the
  blitter's row offsets (`blit.c`: a sprite partly above a bitmap's first row makes the
  source row "negative", and the original reads there): the round's air strike faulted in
  `plain_raw` (2026-12-09); every unsigned offset added to a pointer in `blit.c` now goes
  through `PTR32_OFF` (the 32-bit program unchanged).
* **x87 results:** the 64-bit ABI returns `float`/`double` in `xmm0`, rounded; 32-bit (and
  the original) leave them unrounded in `st(0)`. Functions returning floats that are not
  inlined return `X87_FLOAT`/`X87_DOUBLE` (`long double` on 64-bit).
* **Unset locals:** `unit_walk` and `patrol_order` read locals the original never sets. The
  32-bit entry stubs copied stack slots, which gave each build its own leftovers; all builds
  now start from the previous call's final values (the state check against the original:
  [970, 970, 989, 847] before and after, the originals agreeing with each other to 847).
* **Callbacks** with more arguments: the 64-bit `orig_stdcall_unsafe` passes up to 20.
* **A double close in both builds:** closing the window during a match freed the network
  module's player event twice: the game's network thread closes it when it ends, as the
  original did, and the module's `RtLibFree` closed it again (on Windows a second
  `CloseHandle` only fails; ours is memory). The module now owns it alone. The test harness
  closes every match window this way, which is how it showed: a glibc abort at the end of
  most matches, after the logs were written.

Checks so far: the 32-bit program byte-identical through every step up to the unset-locals
change (after it only `unit_walk` and `patrol_order` differ, and the state check is the same);
Darken mission 12 with a state log, 64 against 32-bit, equal up to tick 942 (the
single-player harness's limit: the AI runs on the displayed-frame clock); two-player matches,
2025 ticks each, no difference between host and joiner, no faults in ours: 64-bit hosting
with 32-bit joining, 64-bit hosting with the original joining, the original hosting with
64-bit joining.

**Our 32-bit build hosting with the 64-bit build joining failed, and the cause was the
original's start-up, not the 64-bit build.** When the host starts the match, both menu scripts
count down (message 0x104, then about a second); the host then loads and tells the players
(0xa28). A joiner that gets 0xa28 before its own countdown has ended takes a path that skips
the screen, tile and radar setup and stops while loading the map (the radar's bitmap is not
there: `radar_set_scale`). The margin is the host's loading time: seconds on the machines of
the time and under Wine, about 30 ms with our native host on one machine. The 64-bit joiner's
countdown ends some 50 ms later than the 32-bit one's, so it loses; the 32-bit joiner loses
the same way when the host's 0x104 reaches it 80 ms late (tried by delaying it in the netplay
module). So two of our native builds over a real network (tens of milliseconds) would hit it
too.

Fixed on the player's side (user's decision, 2026-12-08), in the netplay module: after the host
closes the session, a player keeps 0xa28 back (and what follows it) until its script has set
up the screen (`IsoSetScreenRes` calls the new export `DPLoadReady`), at most 5 s; the message
format is unchanged, so the original can still be either side, and with
`DOMINION_ISO_ORIGINAL` (the tests' reference side) nothing is held. Both failing cases now
play 2025 ticks equal. It is meant as the first half of a start barrier for later network
work (saved network games, skirmish, internet play): once both sides are ours, a "ready"
message to the host can make every player wait until all have loaded.
