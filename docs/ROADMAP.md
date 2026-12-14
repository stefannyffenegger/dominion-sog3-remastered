# Status and roadmap

The current state of the project and what comes next, in one place. The original plan and analysis (2026-11-09) is `PHASE0_ANALYSIS.md`; the other documents are listed at the end.

## Where it stands (2026-12-14)

Every part of the original is rewritten, and the game runs natively on Linux and Windows without Wine and without any of the original's code: the original files are read only as data. **v1.0.0** (2026-12-05) was the faithful release, **v1.1.0** (2026-12-09) added 64-bit Linux. Phase 2 is under way: **v1.2.0** (2026-12-11) and **v1.2.1** brought any screen size and skirmish against computer players; **v1.3.0** (2026-12-14) brings saved network games, Single Player SKIRMISH, the modern mouse buttons (now the default) and the double click, a map editor for multiplayer maps, and updates without the discs. What Phase 2 still has open is listed at its end (Open in Phase 2).

| Part | Status |
|---|---|
| `BmpFont.r32`, `Smacker.r32`, `WAVEPLAY.R32`, `NETPLAY.R32` | ours |
| `Rtlib32.dll`, the engine | ours; its data (tables, resources) is read from the original file (`Rtlib32_orig.dll`) |
| `ISO.R32`, the game logic | ours: all 1,811 game functions the game can reach are rewritten; its data is read from the original file (`ISO_orig.dll`) |
| `dominion.exe`, the launcher | ours |
| the platform layer (`src/platform`) | everything the modules need from the system: on Windows the Windows API, on Linux SDL3 and POSIX (also on Windows with SDL3, `DOM_WINDOWS_SDL`) |
| the installers (`src/setup`) | Linux and Windows: from the player's discs or disc images, the music ripped from the discs (`INSTALL.md`) |

* The Linux build is one program with every module linked in, 64-bit (since v1.1.0) or 32-bit; the Windows build our `dominion.exe` and modules, 32-bit.
* It plays like the original: scripted test games compute the same battle tick by tick as the original program, on Windows (under Wine) and natively on Linux; the builds play multiplayer together and with the original, and load each other's saves (`TESTING.md`, `STEP3B_NATIVE.md`).
* The functions no test reaches (most of parts 330-460, mostly the map editor, network-only and AI code) are ported but unchecked. Our map editor now runs the original's saving code (`scenario_save`, `sdl_save`, `sdl_load`, `sdc_save`), checked by its output: a shipped map saved again matches the shipped files.

## Phase 1 (done)

The steps were split this way in the plan check of 2026-11-15 (`PHASE0_ANALYSIS.md` section 6).

1. **Step 3a, `ISO.R32` without the original's code** (`STEP3A_ISO_DATA.md`): done, **v0.9.0**.
2. **Step 3b, our own executable, the platform layer and SDL3** (`STEP3B_NATIVE.md`): done.
3. **Installers for Linux and Windows** (`INSTALL.md`): done.
4. **v1.0.0, the faithful release:** the above. Phase 2 starts after it.
5. **Step 3c, 64-bit** (`STEP3C_64BIT.md`): our code addresses the original's structures by offset, with 32-bit pointers inside them. The plan (2026-12-08): keep the layouts, keep everything they point to below 4 GB, and read pointer fields as 32 bits; naming the structures comes later. Done for Linux, **v1.1.0**. Windows stays 32-bit (user's decision, 2026-12-09: 64-bit Windows runs it, and a 64-bit Windows build means reworking the per-module DLL build); it comes back if a need appears.
6. **Tests for the unchecked code:** new scenarios for what no test reaches (`TESTING.md` section 5). Partly done (aircraft, computer players, multiplayer extras, developer displays, 2026-12-07/08); the rest stays open alongside Phase 2.

## Phase 2: changes to the game

Phase 2 builds on main, after the faithful release (v1.0.0). Changes that alter gameplay get a switch back to the original's behaviour ("classic" options).

* **Any resolution** (first; plan agreed 2026-12-10), in three steps:
  1. **The original's four sizes:** the engine has 640x480, 800x600, 1024x768 and 1280x1024, each with its own interface art and button positions (`intfcoor.tbl`), chosen in Options (Screen Size). Our build showed the larger ones shrunk into a 640x480 window, because its desktop was always 640x480; the desktop now has the size of the video mode, as the Wine set-up's does, and the window fits the screen. The battle view, a selection, a build tab and the radar look as the original's at 800, 1024 and 1280 (only animations differ). Done.
  2. **Free sizes:** the battle view fills any size, also wide screens; the interface uses the largest original art set that fits. The view sizes, the scroll box and the radar scale, tabled for the four widths, become calculated. Done as `[Remastered] Resolution=screen` (the default since the zoom came) or `WxH` (`classic`: the original's behaviour): the original's coordinates have their origin in the screen's middle; it moves down so that the art's screen lies at the bottom in the middle of the larger one, and the view reaches up to the top and out to the sides. The video mode the script reads is capped to what fits. The map's tiles clip to the map where it is (a small map no longer fills the view with old pixels), the pause screen shows only its own art, and the texts and the view's centre that the original placed from the screen's size take the move into account. Tested at 1280x720 (800 art), 1920x1080 (1024) and 2560x1440 (1280); the four original sizes are unchanged. Beside the panel on a wide screen: black (user's choice from mock-ups of black, the map, plain metal and the panel's edge repeated; kept for now).
  3. **A zoom setting** (Auto, 1x, 1.5x, 2x: screen pixels per game pixel), so that the 1998 sprites stay a sensible size on large screens. Done as `[Remastered] Zoom` (default `auto`: the most that leaves at least 900 rows): the game runs at the size divided by the zoom and the picture is scaled up when shown; the interface art follows the smaller size. Tested at 2560x1440 (auto: 1.5x, 1704x960 with the 1024 art; selecting works through the scaling) and 1920x1080 with 2x (960x540, the 640 art). A full-screen window is now made at the screen's size (without a window manager it kept the game's).

  A larger view shows more of the map, also in multiplayer: fine (user's decision), as between the original's sizes.
* **Skirmish:** games against computer players. We found none in the original (the multiplayer lobby offers no computer players), but mission scripts can make any of the 8 slots a computer player (`SET_COMPUTER_PLAYER`).
  * **In multiplayer: done.** In the lobby the host clicks an empty row of the player list to add a computer player, its race to change the race, its name to remove it. The host's game runs it (`src/iso/skirmish.c`: a build plan, scouting of the other start positions, attack waves; the AI's own rules for defence and targets); the others see its units like any player's. Tested with three players on 3_Death Valley: the computer builds its base, finds the humans and attacks, and both sides stay in step. The original blocks its AI in network games in several places (`HIDDEN_AND_UNUSED.md`, Multiplayer); those blocks are lifted only when the lobby has computer players.
  * **Single player: works by hosting alone.** Multi Player, TCP/IP, Host, then add computer players in the lobby and start: the match plays like a network one with nobody else in it. Tested on 2_2Prong, split by water: the computer bridges it, marches over and wins; the statistics screen follows (`tests/game/solo_skirmish.sh`).
  * **Single Player, SKIRMISH: done.** The Single Player menu's free row (under MISSION) leads to the lobby (`src/rtlib/skirmish_menu.c`). In the game script the menus are a table (array 0x13: per menu the buttons' next menus, on/off, handlers and label sprites); the row gets the next menu "connection type", a handler our script runner catches, and a label: a copy of MISSION's sprite record whose bitmap, a copy of MISSION's entry, is made of letters of the MISSION, BACK and SEARCH labels (they are coded sprites: pixel runs and shadow runs). The handler then walks the original's hosting menus for the player, each step once the menu takes clicks again: TCP/IP, the callsign (typed as "Player" when none is stored), CREATE, the game name ("Skirmish" when none). NETPLAY then creates the session without sockets (`RtTakeLocalSession`, a new export of ours). Tested at 640x480 and 1920x1080 (32 and 64 bits): to the lobby in about 8 seconds, a match with a computer player, its end and statistics, back to the menu and a second skirmish; no port open; a normal host afterwards listens as before.
  * When an attack wave is due and the computer knows of no enemy (none in sight: the AI's strike task needs one), the whole army hunts: its idle units go to the other start positions in turn, as the scouts do. Without it the computer sometimes killed the first unit it met and then waited for good (2 of 4 solo runs); with it 3 of 3 won.
  * The units' own attack chase gives up after the first leg of a long way (a bridge, or just far), so the attack wave goes in hops of at most 600 pixels (`march` in `skirmish.c`), like the scouts. In network games a computer unit on a long drive sometimes still runs ahead on the host for a while: in some matches by up to 320 pixels for about 800 ticks, in one by 2,466 pixels for about 2,800 ticks (the joiner's copy waited about 1,000 ticks for its path, then caught up). Matches differ from run to run (the AI's turns follow the wall clock), and the cause is not found yet. Which units exist, and their owners, stay the same on all sides.
  * **Next:** difficulty levels and a smarter AI. The economy still overbuilds Power Plants (it keeps the refineries' grid under a fifth used, as their output falls with the power used).
* **Saving and resuming multiplayer matches: done.** The original can't (its in-game menu hides LOAD/SAVE in network games). Now the menu's LOAD/SAVE saves (LOAD stays off), with one more chunk: the computer players' planners (`src/iso/netresume.c`). The host's lobby lists its network saves after the maps, as their map; the players check that map as usual. At the start the host sends the save packed (NETPLAY's file transfer, `DPSendFileTo`, while the lobby waits) and marks the start message instead of dealing start places; every machine loads the save with the network flag off (no unit messages), keeps the session's own fields (its player, the players' names and network flags, the ready count) and sets the network tick back to 0. Tested with two players saving and resuming on 2_2Prong (both sides stay in step), and host plus computer on 32 and 64 bits.
* **A map editor: first version done** (multiplayer and skirmish maps; `docs/MAPEDITOR.md`). No editor program shipped and the script leads nowhere near the game logic's editor mode, so ours runs inside the game: Single Player, MAP MAKER opens a chosen map frozen (`src/iso/editor.c`), with a panel drawn over the frame by the SDL layer (`plat_overlay_set`): terrain pictures recovered from the shipped maps, single tiles, the terrain set's objects, energy wells, start places; CLEAR for a new map. SAVE writes the map with the original's code (`scenario_save`, `sdl_save`) and compiles the description as the original did (`sdl_load`, `sdc_save`), set up as the original's editor had the game state (no fog bits, the AI's choke points, tech level 13, the shipped maps' rule set); an unchanged map saved again comes out as the shipped file, but for its title and author. Fixed on the way: the description writer read the computer players' posture through a pointer only the original's editor makes; reading a description (`sdl_load`, also used by a multiplayer client without the host's `.sdc`) waited for the original C library's end-of-file flag and never ended; the writer left each empty AI rule file open (8 of the C library's 17 file slots a save); the SDL layer typed capitals as small letters. Tested on Linux 32 and 64 bits and the Windows build under Wine, at 640x480 and 1920x1080: editing, saving (the same files on all), the map in the SKIRMISH list, a match on it, leaving and a skirmish after.
  * **New maps: done.** The editor's lobby list starts with blank maps of each terrain set in four sizes (Small 64x128 to Huge 256x512); their files are written when one is chosen and deleted once it is open. Saving a large blank map crashed in the choke points' flood fill (its fixed stack); fixed with a stack sized to the map. The lobby's list scrolls with clicks on the ends of the bar right of it.
  * **Next:** undo, missions (units, objectives, AI rules: `.wxp`). More ideas: `MAPEDITOR.md`, "Possible additions".
* **Mouse: done.** `[Remastered] MouseButtons=modern`, the default since 2026-12-14 (`classic`: the original's): the left button selects, the right one orders (`map_left_click`, `map_right_click` in `src/iso/click.c`: the original's click logic, with the right click's "order only" mode moving the selection where no order fits); a held right press keeps the popup menu. In both schemes a double click on one of the player's units selects its kind on the screen (as in Age of Empires II; the original had nothing like it: its double click, a click on the unit selected alone, runs the kind's own action, which the Recon (scouting), the transport pads (landing) and some firing units keep; for the rest it only showed the range), so that soldiers can be given the infantry-only orders (Crawl, Kneel, Stand) without picking them one by one. Also fixed: the SDL layer sent a quick second press as a double-click message, which no window of the game takes (Windows sends it only to windows that ask), so the second click was lost. Tested on Human mission 1 (32 and 64 bits): selecting, moving, the double click, the popup menu after it with Crawl, the vehicle as a target, the groups test.
* **The Hover APC:** tedious to use. A click on it while it is docked picks its Hover Pad, and boarding needs a click on its hovering sprite (its ground spot gives a plain move).

### Open in Phase 2 (2026-12-14)

* **Computer players:** difficulty levels and a smarter AI; the economy overbuilds Power Plants; in network games a computer unit on a long drive sometimes runs ahead on the host for a while (cause not found; see Skirmish above).
* **Map editor:** done for now (2026-12-14); undo, missions (`.wxp`) and the other additions are ideas for later (`MAPEDITOR.md`, Possible additions).
* **The Hover APC** (above): docking and boarding by click.
* **From the original plan** (`PHASE0_ANALYSIS.md`, Phase 2), not started:
  * crash fixes (none known open; `crash.txt` reports from players would show them);
  * multiplayer: a lobby or relay server (now: a host's address typed, or found on the local network), rejoining after a disconnect;
  * quality of life: rebindable keys, larger selections and control groups, faster game speeds (any resolution, a window and scaling, the mouse buttons are done).
* **Testing:** Windows itself (the user's Windows 11 install of v1.0.1 worked) and the functions still unchecked (`TESTING.md` section 5). Real networks: the user played a whole match with two PCs and two computer players on v1.2.1.
* **Relay server: left for now** (user's decision, 2026-12-14): there is no open relay fit for a game, and running one needs a hosted service. Without one, these would help: the host's router opened by UPnP or NAT-PMP (most home routers), IPv6 (no NAT), and virtual LANs such as Tailscale or ZeroTier, which work already with a typed address.

## Phase 3: a "Definitive Edition"

New renderer, art, UI and sound; the outlook on AI upscaling is in `PHASE3_UPSCALING.md`. It needs tools to export and load the game's assets (sprites, tiles, videos), the part of Phase 0 that was skipped.

## Open questions

* **Single-player state checks agree only up to about tick 950-1000**, even between two runs of the original (`TESTING.md` section 3). Some logic runs per displayed frame rather than per game tick.
* **Windows is little tested:** our tests run under Wine; the user's Windows 11 install of v1.0.1 and a two-PC match on v1.2.1 worked.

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
| `STEP3C_64BIT.md` | step 3c: the 64-bit build |
| `INSTALL.md` | installing and playing: the installers, the music, the settings |
| `TESTING.md` | how the rewrite is checked against the original, and what the tests miss |
| `MANUAL_TESTS.md` | quick checks by hand for what the automated tests can't do reliably |
| `HIDDEN_AND_UNUSED.md` | hidden settings, cheats, debug features, unused content and the original's bugs |
| `PHASE3_UPSCALING.md` | the outlook on AI upscaling of art, cutscenes and sound |
