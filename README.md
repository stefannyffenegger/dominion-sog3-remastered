# Dominion: Storm Over Gift 3 — Remastered

A source port of *Dominion: Storm Over Gift 3* (Ion Storm, 1998), a real-time strategy game. The goal is a game that runs natively on today's Windows and Linux, plays exactly like the original, and later gets optional extras (higher resolutions, upscaled cutscenes).

**You need your own copy of the game.** This repository contains no game data: no graphics, sounds, videos, music, maps or original program files. The tools here only work with the files from your own discs.

## Status

Playable natively on Linux and Windows, without Wine and without any of the original's code: the original files are read only as data (graphics, maps, missions, sounds, videos, texts, and the original engine and game logic's tables). It plays exactly like the original: scripted test games compute the same battle, tick by tick, as the original program, and the Linux and Windows builds play multiplayer together and with the original.

The original game consisted of `dominion.exe`, an engine (`Rtlib32.dll`, the "7th Level Runtime Player") and plugin modules. Each was rewritten, tested against the original:

| Module | What it does |
|---|---|
| `dominion.exe` | the launcher |
| `Rtlib32.dll` | the engine: scripts, sprites, display, input, sound |
| `ISO.R32` | the game logic: units, AI, combat, interface |
| `BmpFont.r32` | bitmap fonts (pixel-identical) |
| `Smacker.r32` | cutscene playback (our own Smacker decoder) |
| `WAVEPLAY.R32` | sound effects and music (the CD music from ripped files) |
| `NETPLAY.R32` | multiplayer (TCP/IP, no DirectPlay needed) |

Under them is a platform layer (`src/platform`): SDL3 for the window, display, sound and input (on Windows too), with Windows' or POSIX's own functions for the rest. A Windows-API version (DirectDraw, DirectSound), the original's way, is kept for the comparison tests under Wine. The Linux build is one program with every module linked in, 64-bit or 32-bit. Extras so far: any screen size with a zoom setting, and computer players in multiplayer games (the host clicks an empty row of the lobby's player list to add one, its race to change it, its name to remove it; hosting alone makes it a single-player game). More are planned: see [`docs/ROADMAP.md`](docs/ROADMAP.md).

Along the way we document hidden settings, cheat codes, debug features and unused content found in the game: [`docs/HIDDEN_AND_UNUSED.md`](docs/HIDDEN_AND_UNUSED.md).

## Installing and playing

You need the original game: the English Windows release, version 1.1, as its discs or disc images (`DOMINION1.iso`, `DOMINION2.iso`). Download a release, run `dominion-setup` and follow it; it unpacks the game from your discs and can rip the music (CD audio, which disc images usually lack) from the physical discs. See [`docs/INSTALL.md`](docs/INSTALL.md).

## Building

* **Linux** (the native build and the Linux installer): CMake 3.20+, GCC and SDL3 (Fedora: `SDL3-devel`); for the 32-bit build GCC's 32-bit support and the 32-bit SDL3 (Fedora: `glibc-devel.i686 libatomic.i686 SDL3-devel.i686`).
  ```sh
  cmake -B build-linux64 -DCMAKE_TOOLCHAIN_FILE=cmake/linux64.cmake
  cmake --build build-linux64      # build-linux64/src/launcher/dominion, build-linux64/src/setup/dominion-setup
  cmake -B build-linux -DCMAKE_TOOLCHAIN_FILE=cmake/linux32.cmake
  cmake --build build-linux        # the same, 32-bit
  ```
* **Windows** (cross-compiled): the MinGW-w64 32-bit compiler (Fedora: `mingw32-gcc`) and `mingw32-SDL3`.
  ```sh
  cmake -B build-wsdl -DCMAKE_TOOLCHAIN_FILE=cmake/mingw32.cmake -DDOM_WINDOWS_SDL=ON
  cmake --build build-wsdl         # dominion.exe, platform.dll and the modules: the release's
  cmake -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw32.cmake
  cmake --build build              # the Windows-API build (the tests' reference), dominion-setup.exe
  ```
* `tools/package.sh VERSION` makes the release archives into `dist/`.

### Under Wine, for the comparison tests

The tests compare our build with the original under Wine (`docs/TESTING.md`). That needs Wine (tested with Wine 11 Staging), `7z` (p7zip) and Python 3:

```sh
tools/setup_wine.sh /path/to/folder/with/the/iso/files 640   # the original, into its own Wine prefix
tools/install_modules.sh                                     # our Windows build over its modules (*.orig kept)
tools/run_wine.sh
```

`tools/install_modules.sh --restore` puts the original modules back; see [`docs/PHASE1A_WINE.md`](docs/PHASE1A_WINE.md) for the patches the original needs under Wine. With `DOMINION_NATIVE=build-linux/src/launcher/dominion` the test scripts run the native build instead.

## For developers

* `src/`: our modules, one folder each. The engine (`src/rtlib`) and the game logic (`src/iso`) were rewritten function by function, each part tested against the original. They now run none of the original's code; the original files are read as data only. For comparison runs, `ISO_shell.R32` (test-only) still runs the original game logic with our rewrites patched in (`DOMINION_ISO_ORIGINAL=name,...` keeps parts original).
* `tests/`: comparison tests against the original (byte-exact codec and blitter tests, scripted game sessions with screenshots, and a tick-by-tick log of every unit's state). See [`docs/TESTING.md`](docs/TESTING.md).
* `src/setup`: the installer. `tools/`: packaging, test setup, install, patch and analysis scripts.
* `docs/ROADMAP.md`: the status, the next steps and the plans for later phases, with a list of all documents.
* `docs/PHASE1B_MODULES.md`: how each module works, part by part.

Reverse-engineering material (disassemblies, decompiler output) is kept out of the repository.

## License

The code in this repository is licensed under the GNU General Public License, version 3 ([`LICENSE`](LICENSE)). This covers our code only, not the game.

## Legal

*Dominion: Storm Over Gift 3* and its content are the property of their respective owners. This project is not affiliated with or endorsed by them. It contains no part of the original game; you need a legally obtained copy to use it. The code here was written for this project, reimplementing the original's behaviour from analysis of the program for compatibility and preservation.
