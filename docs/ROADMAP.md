# Status and roadmap

The current state of the project and what comes next, in one place. The original plan and analysis (2026-11-09) is `PHASE0_ANALYSIS.md`; the other documents are listed at the end.

## Where it stands (2026-12-01)

| Part | Status |
|---|---|
| `BmpFont.r32`, `Smacker.r32`, `WAVEPLAY.R32`, `NETPLAY.R32` | ours |
| `Rtlib32.dll`, the engine | ours; none of the original's code runs, its data (tables, resources) is read from the original file (`Rtlib32_orig.dll`) |
| `ISO.R32`, the game logic | ours: all 1,811 game functions the game can reach are rewritten. Since step 3a (v0.9.0) none of the original's code runs; its data is read from the original file (`ISO_orig.dll`) |
| `dominion.exe`, the launcher | ours (step 3b stage 1); no original code runs any more |

* The game runs under Wine on Linux, with our modules installed over an installed copy (`README.md`). Windows should work, but is untested.
* Everything is still a 32-bit Windows program: the engine draws with DirectDraw, plays sound with waveOut and runs a Windows message loop.
* Every rewritten part is checked against the original by whole-game test runs (`TESTING.md`). The functions no test reaches (most of parts 330-460, mostly the map editor, network-only and AI code) are ported but unchecked.

## Next: the rest of Phase 1b

The steps were split this way in the plan check of 2026-11-15 (`PHASE0_ANALYSIS.md` section 6).

1. **Step 3a, `ISO.R32` without the original's code** (`STEP3A_ISO_DATA.md`): done. Tagged **v0.9.0**: every module is ours, the game still runs under Wine with the original `dominion.exe`.
2. **v1.0.0, the faithful release:** tagged once our own executable runs natively (step 3b), still playing exactly like the original. Phase 2 starts after it.
3. **Step 3b, our own executable and SDL3** (`STEP3B_NATIVE.md`; stage 1, our launcher, is done): a replacement for `dominion.exe`, and SDL3 for the window, drawing, sound and input. The engine's DirectDraw, waveOut and window code is the main work. The result is a native 32-bit Linux build, without Wine.
4. **Installers for Linux and Windows:** they read the player's discs or disc images, unpack the game's data and install our program. The CD music needs the physical discs once, to rip it, because disc images usually lack the audio tracks. All other game content (graphics, maps, missions, sounds, videos, scripts) comes from the discs too, and can't be shipped with the project.
5. **Step 3c, 64-bit:** our code addresses the original's structures by offset, with 32-bit pointers inside them. Naming the structures and widening the pointers comes first.
6. **Tests for the unchecked code:** new scenarios for what no test reaches (`TESTING.md` section 5).

## Phase 2: changes to the game

Phase 2 builds on main, after the faithful release (v1.0.0). Changes that alter gameplay get a switch back to the original's behaviour ("classic" options).

* **Skirmish:** a single-player game against one or more computer players. We found none in the original (the multiplayer lobby offers no computer players), but mission scripts can make any of the 8 slots a computer player (`SET_COMPUTER_PLAYER`), so a generated or custom map may be enough. The AI's terrain analysis (`ta_run`), which such maps need, is ported but untested. Computer players in multiplayer are harder: the original blocks them in network games, and they would have to stay in lockstep.
* **Saving and resuming multiplayer matches:** the original can't.
* **A map editor:** the editor's logic is in the game logic and is ported: tile tools, path editing (`editpath.c`), the path table (`pathtable.c`), saving maps and their scenario descriptions (`scensave.c`, `sdlsave.c`), and exporting the map as a bitmap. But no editor program shipped, and no known menu, key or switch opens editor mode. First check whether the game's script (`DOMINION.bin`) still leads there; then build our own editor screen on this logic. Its saving has never run in a test and has known bugs (`HIDDEN_AND_UNUSED.md`).
* **The Hover APC:** tedious to use. A click on it while it is docked picks its Hover Pad, and boarding needs a click on its hovering sprite (its ground spot gives a plain move).
* **From the original plan** (`PHASE0_ANALYSIS.md`, Phase 2):
  * crash fixes;
  * multiplayer: a lobby or relay server, rejoining after a disconnect;
  * quality of life: any resolution, windowed mode, rebindable keys, larger selections, faster game speeds.

## Phase 3: a "Definitive Edition"

New renderer, art, UI and sound; the outlook on AI upscaling is in `PHASE3_UPSCALING.md`. It needs tools to export and load the game's assets (sprites, tiles, videos), the part of Phase 0 that was skipped.

## Open questions

* **Single-player state checks agree only up to about tick 950-1000**, even between two runs of the original (`TESTING.md` section 3). Some logic runs per displayed frame rather than per game tick.
* **Windows and real networks are untested:** so far everything was tested under Wine, with matches on one machine.

## Documents

| Document | Contents |
|---|---|
| `README.md` | what the project is, install and run |
| `ROADMAP.md` | this page: status and what comes next |
| `PHASE0_ANALYSIS.md` | the original analysis and plan (2026-11-09) and the plan check (2026-11-15) |
| `PHASE1A_WINE.md` | running the original under Wine: the problems and patches |
| `PHASE1B_MODULES.md` | every rewritten module and part, how it works and what was found |
| `STEP3A_ISO_DATA.md` | step 3a: the game logic without the original's code |
| `STEP3B_NATIVE.md` | step 3b: our own executable, and the game without Windows |
| `TESTING.md` | how the rewrite is checked against the original, and what the tests miss |
| `HIDDEN_AND_UNUSED.md` | hidden settings, cheats, debug features, unused content and the original's bugs |
| `PHASE3_UPSCALING.md` | the outlook on AI upscaling of art, cutscenes and sound |
