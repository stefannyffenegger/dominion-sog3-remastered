# Dominion: Storm Over Gift 3 — Remastered

A source port of *Dominion: Storm Over Gift 3* (Ion Storm, 1998), a real-time strategy game. It runs natively on today's Windows and Linux, plays exactly like the original, and adds extras: any screen size, computer players to skirmish against, saved network games, modern mouse buttons and a map editor, with more to come.

**You need your own copy of the game.** This repository contains no game data: no graphics, sounds, videos, music, maps or original program files. The tools here only work with the files from your own discs.

## Download and play

**[Download the latest release](https://github.com/stefannyffenegger/dominion-sog3-remastered/releases/latest)** (currently [1.4.0](https://github.com/stefannyffenegger/dominion-sog3-remastered/releases/tag/v1.4.0)). You need the original game: the English Windows release, version 1.1, as its two discs or as disc images (`DOMINION1.iso`, `DOMINION2.iso`).

**Windows** (64-bit or 32-bit, no administrator rights needed):

1. Download `dominion-sog3-VERSION-windows.zip` and unpack it.
2. Run `dominion-setup.exe` and pick disc 1 and disc 2 (an image file, or the disc in the drive).
3. Start the game from the Start menu or the desktop shortcut.

**Linux:**

1. Install SDL3 (Fedora: `sudo dnf install SDL3`; Debian, Ubuntu: `libsdl3-0`).
2. Download `dominion-sog3-VERSION-linux.tar.gz` (64-bit) and unpack it.
3. Run `dominion-setup` and pick disc 1 and disc 2; start the game from the menu entry or the desktop icon.

**The music** is CD audio, which disc images usually lack: the installer offers to rip it from the physical discs, and you can do that later with `dominion-setup --music`. Without it the game plays silently between its sound effects.

**To update**, run the new version's `dominion-setup`: it finds the installed game and updates the program without the discs; your settings and saved games stay.

Once in the game:

* It starts full screen; **Alt+Enter** switches to a window and back.
* The battle fills your screen. For the larger interface, choose Options, Screen Size, 1280x1024 (a new install sets it; an update keeps your old choice).
* **Against computer players:** Single Player, SKIRMISH opens the lobby for a game of your own (no network is opened). In the lobby, click an empty row of the player list to add a computer player, its race to change it, its name to change its level (Normal AI, Hard AI, Easy AI); a right click on its name removes it. With friends: Multi Player, TCP/IP, Host; they join and the computer players join the fight.
* **Game speed:** Num+ and Num- (or + and - on the main keyboard) change it, as in the original. Against computer players only, it now goes up to 20 ms a tick, three times the usual speed (a game with other people stops at 40 ms, as before); the host sets it.
* **Keys:** a `[Keys]` section in `Dominion.ini` rebinds them, e.g. `F9=Num+` or WASD scrolling; see [`docs/INSTALL.md`](docs/INSTALL.md).
* **Selecting:** double-click one of your units to select all of its kind on the screen (with Shift: add them). Handy for giving soldiers alone orders such as Crawl.
* **Modern mouse buttons** (the default): the left button selects, the right button gives orders; hold the right button for the popup menu. `MouseButtons=classic` in `Dominion.ini` (`[Remastered]`) brings back the original's buttons.
* **Multiplayer** is over TCP/IP: a host on your local network is found by itself; over the internet, type the host's address. Windows and Linux players play together.
* **Saving a network game:** Escape, LOAD/SAVE, SAVE, as in single player. To go on later, the host opens the lobby again and picks "Saved <name>" at the end of the map list; the others join as usual and get the saved game from the host when the match starts. Each player takes the side of their row in the lobby.

More detail (install folders, the settings in `Dominion.ini`, ripping the music by hand, installing from scripts): [`docs/INSTALL.md`](docs/INSTALL.md). If the game crashes on Windows, it leaves `crash.txt` in its folder: please attach it to a [bug report](https://github.com/stefannyffenegger/dominion-sog3-remastered/issues).

## What's in it

* **The whole game, native:** all campaigns, the cutscenes, multiplayer, on today's Windows and Linux, without Wine, DirectX or compatibility settings.
* **Plays exactly like the original:** scripted test games compute the same battle, tick by tick, as the original program, and our builds play multiplayer with the original.
* **Any screen size** (1.2.0): the original's four video modes work, the battle fills the screen, and a zoom setting keeps the sprites a sensible size on large screens.
* **Computer players** (1.2.0): skirmish against the computer on the multiplayer maps, alone or with friends. In three levels since 1.4.0: Easy, Normal and Hard.
* **Saved network games** (1.3.0): save a multiplayer or skirmish match and go on with it later, computer players included.
* **Single Player, SKIRMISH** (1.3.0): straight to a lobby of your own, without the multiplayer menus or a network port.
* **Mouse** (1.3.0): a double click selects all units of a kind on the screen; modern buttons by default (left selects, right orders; the original's as an option).
* **Map editor** (1.3.0, first version): Single Player, MAP MAKER. Start a new map (four terrain sets, four sizes) or edit a multiplayer map in the game itself: terrain pictures, tiles, trees and rocks, energy wells, start places, saved as a new map for multiplayer and skirmish.
* **Faster game speed** (1.4.0): a skirmish against computer players runs up to three times the usual speed; + and - on the main keyboard work like the keypad's.
* **Rebindable keys** (1.4.0): any key can do what another does, or nothing (`[Keys]` in `Dominion.ini`).
* What comes next: [`docs/ROADMAP.md`](docs/ROADMAP.md).

Along the way we document hidden settings, cheat codes, debug features and unused content found in the game: [`docs/HIDDEN_AND_UNUSED.md`](docs/HIDDEN_AND_UNUSED.md).

## How it works

Nothing of the original's code runs: the original files are read only as data (graphics, maps, missions, sounds, videos, texts, and the original engine and game logic's tables). The original game consisted of `dominion.exe`, an engine (`Rtlib32.dll`, the "7th Level Runtime Player") and plugin modules. Each was rewritten, tested against the original:

| Module | What it does |
|---|---|
| `dominion.exe` | the launcher |
| `Rtlib32.dll` | the engine: scripts, sprites, display, input, sound |
| `ISO.R32` | the game logic: units, AI, combat, interface |
| `BmpFont.r32` | bitmap fonts (pixel-identical) |
| `Smacker.r32` | cutscene playback (our own Smacker decoder) |
| `WAVEPLAY.R32` | sound effects and music (the CD music from ripped files) |
| `NETPLAY.R32` | multiplayer (TCP/IP, no DirectPlay needed) |

Under them is a platform layer (`src/platform`): SDL3 for the window, display, sound and input (on Windows too), with Windows' or POSIX's own functions for the rest. A Windows-API version (DirectDraw, DirectSound), the original's way, is kept for the comparison tests under Wine. The Linux build is one program with every module linked in, 64-bit or 32-bit.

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
