# Installing

You need your own copy of the game: the English Windows release of *Dominion: Storm Over Gift 3*, version 1.1, as its two discs or as disc images (`DOMINION1.iso`, `DOMINION2.iso`). Nothing of the game is included in this project; the installer takes everything from your discs.

Download the archive for your system from the [latest release](https://github.com/stefannyffenegger/dominion-sog3-remastered/releases/latest) (currently [1.2.1](https://github.com/stefannyffenegger/dominion-sog3-remastered/releases/tag/v1.2.1)). To update, download the new version and run its `dominion-setup`: it finds the installed game and offers to update it, which replaces only the program (no discs needed; your saved games and music stay). If any of your `[Remastered]` settings differ from the defaults, it lists them and asks whether to keep them or reset them. "Install again..." installs from the discs as the first time did.

## Linux

1. Install SDL3 from your distribution (Fedora: `sudo dnf install SDL3`; Debian, Ubuntu: `libsdl3-0`).
2. Unpack `dominion-sog3-VERSION-linux.tar.gz` and run `dominion-setup` in it. (On a 32-bit system, or to play the 32-bit build, take `dominion-sog3-VERSION-linux-i686.tar.gz` instead; it needs the 32-bit SDL3, on Fedora `SDL3.i686`.)
3. It asks for disc 1 and disc 2: an image file, or the disc itself (a disc in the drive is found by itself). The game goes to `~/.local/share/dominion-sog3/game`, its settings (`Dominion.ini`) to `~/.local/share/dominion-sog3/windows`.
4. It offers a menu entry and a desktop icon; or start `~/.local/share/dominion-sog3/game/dominion`. "Choose folder..." installs the game elsewhere.

## Windows

1. Unpack `dominion-sog3-VERSION-windows.zip` and run `dominion-setup.exe` in it.
2. It asks for disc 1 and disc 2, as on Linux. The game goes to `%LOCALAPPDATA%\dominion-sog3\game`, its settings to `%LOCALAPPDATA%\dominion-sog3\windows`: no administrator rights are needed.
3. It offers shortcuts in the Start menu and on the desktop; or start `dominion.exe` in the game folder. "Choose folder..." installs the game elsewhere (the settings stay in `%LOCALAPPDATA%`). If the game ever crashes, it leaves `crash.txt` in its folder: please attach it to a bug report.

## The music

The game's music is CD audio on the discs, which disc images usually don't have. The installer offers to rip it from the physical discs (both, a few minutes each), and you can do that later with `dominion-setup --music`. If you ripped it before, choose "I have the files..." and put the WAV files into the folder it opens: disc 1's tracks into `music/DOMINION1`, disc 2's into `music/DOMINION2`, named `track02.wav`, `track03.wav` ... (`track02.cdda.wav`, as `cd-paranoia` writes them, works too). Without music the game plays silently between its sound effects, as the original did without its disc.

## Playing

* Full screen by default; **Alt+Enter** switches to a window and back.
* Our own settings are a section of `Dominion.ini` (in the settings folder above; the game adds any that are missing, with their defaults, when it starts): `[Remastered]` with `Fullscreen=1` (0: a window), `WindowScale=2` (the window's size, the video mode's size times this, made smaller when it wouldn't fit on the screen), `Scale=fit` (or `integer`: whole pixels, with wider black borders), `Resolution=screen` (the battle view fills the screen, with the interface of the largest video mode that fits and is not larger than the one chosen in the options, at the bottom in the middle; or a size such as `1920x1080`; `classic`: the battle at the video mode's size, as in the original; the menus stay 640x480 in all), `Zoom=auto` (with a `Resolution` other than `classic`: screen pixels per game pixel, `1`, `1.5` or `2`; `auto` takes the most that leaves the battle at least 900 rows: 1 on a 1080-row screen, 1.5 on 1440, 2 on 2160).
* The game's own settings (video mode, speed, sound) are in the same file's `[Dominion]` section and its options screen, as in the original. The video mode (Options, Screen Size: 640x480, 800x600, 1024x768 or 1280x1024; a new install sets 1280x1024, an update keeps the old choice) sets the interface's size, and with `Resolution=classic` also the battle view's; the menus stay 640x480, scaled to the window. A window opens at the size chosen when the game starts.
* Multiplayer: TCP/IP. The host is found on the local network; over the internet, type the host's address (the host's port must be reachable). The Linux and Windows builds play together, and with the original under Wine. The first time you host, Windows may ask to let the game use the network.
* Computer players: the host clicks an empty row of the lobby's player list to add one, its race to change it, its name to remove it. The host's game runs them; the other players see their units like anyone else's. For a single-player skirmish: Single Player, SKIRMISH. It goes through the hosting menus for you (TCP/IP, your last callsign or "Player", CREATE, your last game name or "Skirmish") to the lobby, and the game opens no network port; ABORT in that lobby leads to the Multi Player menus, as after hosting. A computer player upgrades its structures when it can spare the materials, and gives up once it has lost its Main Plant, Headquarters and Refineries and can't afford a new Main Plant: its remaining units warp out.
* Saving a network game: any player can save from the in-game menu (Escape, LOAD/SAVE), into the same folder as single-player saves. To resume, the host picks "Saved <name>" at the end of the lobby's map list (only the host's own saves are listed, and only those whose map it has); the joiners need the map, as for a new match. When the match starts, the host sends the save to the others (it arrives in their maps folder as `netresume.pak` and is deleted after loading), and every player takes the side of their row in the lobby: row 1 the saved player 1, and so on. Add the computer players in their old rows to have them go on; a human in a computer's old row takes over its side, and a computer added in a human's old row plays on from there. Saves made before this version, and single-player saves, aren't listed.

## Without the installer

`dominion-setup` takes options for scripts: `--disc1 PATH --disc2 PATH` (images, discs or folders), `--dest DIR` (the game folder), `--no-music`, `--yes` (no questions). To build everything yourself see the README's "Building" section and `tools/package.sh`.
