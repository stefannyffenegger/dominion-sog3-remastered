# Step 3b: our own executable, and the game without Windows

After step 3a (v0.9.0) every module is ours, but two things still tie the game to Windows and Wine:
* the original `dominion.exe`;
* our modules' own calls into Windows.

Step 3b removes both. The result is a native 32-bit Linux build, the faithful release v1.0.0 (`ROADMAP.md`). It stays 32-bit because our code addresses the original's structures with 32-bit pointers in them; 64-bit is step 3c.

## Where we stand (measured 2026-12-02)

**`dominion.exe`** (108 KB) is a small launcher; nearly all of its size is the C library. It:
* makes sure only one copy runs (`FindWindowA`);
* starts the engine (`RtStartup`);
* runs the message loop: `PeekMessageA`, `TranslateMessage`, `DispatchMessageA`, with the engine's `RtService` between messages;
* frees the engine at the end (`RtFree`). It also calls `RtGetGameInfo`.

**Our modules** import 312 different Windows functions, plus the DirectDraw and DirectSound interfaces behind two of those imports:

| Module | Windows functions | Mainly |
|---|---|---|
| `Rtlib32.dll`, the engine | 233 | window and messages (user32 75), drawing (gdi32 44, DirectDraw), sound, CD and timers (winmm 45), files and threads (kernel32 55), settings (advapi32 8), printing (winspool 3) |
| `ISO.R32`, the game logic | 97 | files, threads and the like (kernel32 56), GDI (20, mostly the map bitmap), message boxes and windows (user32 14), time and sound (winmm 7) |
| `NETPLAY.R32` | 63 | Winsock (24), threads |
| `WAVEPLAY.R32` | 28 | DirectSound, threads, files |
| `Smacker.r32` | 23 | DirectDraw, GDI |
| `BmpFont.r32` | 4 | |

The original files are still needed as data:
* `Rtlib32_orig.dll` and `ISO_orig.dll` are mapped with Windows' loader (`LoadLibraryEx`), which relocates them, and the engine takes strings, cursors and icons from their resources.
* The game's data files are opened with Windows paths, and the menu and campaign scripts (`DOMINION.bin`) load the modules by name.

## The plan

### Stage 1: our own launcher (still a Windows program, under Wine)
A small `dominion.exe` of ours that does what the original's does. After this, no original code runs at all: the original files are only read as data. It is quick, and tested with a normal round (`tests/game/round.sh`).

**Status (2026-12-02):** `src/launcher/main.c`, 9.8 KB, no C library. It imports only `RtStartup`, `RtFree`, `RtService` and `RtGetGameInfo` from the engine, and a few window functions.
* The original executable's resources (icon, cursors, strings) are not needed: the engine takes its own from `Rtlib32_orig.dll`, and `RtInit` ignores the module it is given.
* The executable's name still matters: the engine finds the scripts by it (`dominion.exe` → `dominion.bin`).
* `tools/install_modules.sh` installs it and keeps the original as `dominion.exe.orig`.
* Like the original's C start-up, it sets the x87 precision to 53 bits.
* Checked with a full round (`round_launcher1`), passed: single player 847-989, no faults in any match, base and save checks within the original's variation. A first state check on battery power came out at 718 (`TESTING.md`).
* **Timing:** with our launcher the two-player matches agree more closely. The build chain now differs between host and joiner in one window instead of three, destroying a structure on 0-9 ticks instead of about 9,900, and the boarding gaps went from up to 200 to 9. With the original `dominion.exe` put back, the old windows return. In such a window, only bit 0x20 of every unit's flags (+0x3e) differs: `power_grid_sum` marks all units with it, and it is cleared again elsewhere. Host and joiner doing that a tick apart is the frame-driven timing effect of `TESTING.md` section 3. Our launcher shifts the frames' timing against the ticks a little; positions, health and outcomes agree either way. The 53-bit precision is not the cause (the match with it still showed one window).

### Stage 2: a platform layer, still on Windows
A thin interface (`src/platform/`) for everything the modules need from the system. Its first implementation calls Windows, as the modules do today. The modules move onto it one subsystem at a time, and each move is tested under Wine with the usual rounds, because nothing may change in behaviour:
1. **time, timers and threads:** `timeGetTime`, the multimedia timers, threads, critical sections, events;
2. **files, paths and settings:** a path layer that turns the game's Windows paths into real ones, ignoring case as Windows does. Also the `.ini` files (`GetPrivateProfile*`) and the few registry reads;
3. **the original files as data:** our own reader for their sections, relocations and resources (strings, cursors, icons), instead of Windows' loader and resource functions;
4. **modules:** the engine loads plugins by name for the scripts. In a native build all modules are linked into one program, with a table of names instead of `LoadLibrary`/`GetProcAddress`;
5. **window, messages and input:** the engine's window procedure and the messages it sends itself become an event queue of ours. This includes keyboard, mouse and joystick;
6. **display:** DirectDraw's 8-bit surfaces, palette and page flips become one frame buffer and palette that the platform presents. The GDI drawing the modules do into surfaces is replaced by our own;
7. **sound:** waveOut, DirectSound and the CD's MCI become one audio stream. The CD music already plays from ripped files;
8. **sockets:** Winsock becomes BSD sockets;
9. **the rest:** memory (the engine's allocator `winmalloc` is built on Windows' moveable global memory; `LocalAlloc`, `HeapAlloc`), the C library helpers from Windows (`wsprintfA`, `lstrcpyA` and the like, about 400 calls), message boxes, printing (dropped or stubbed), the wallpaper, the shell.

**How it is built:** `src/platform/platform.h` is the interface; `src/platform/win32/` the Windows implementation, a static library linked into every module. Each of its functions is the Windows call the modules made before.
* Handles (threads, events) are pointers, 4 bytes in the 32-bit build, because some live in the original's data: ISO's network thread and its three events.
* A lock (`PlatMutex`) is kept in place, in 24 bytes: the size of a Windows `CRITICAL_SECTION` and of an i386 `pthread_mutex_t`. The original's data holds five of them.
* An event can cross modules: `NETPLAY.R32` makes the session's event and sets it, and the game logic waits on it.
* The test-only shell (`hooks.c`, `crtcheck.c`) and the launcher stay plain Windows code.

**Subsystem 1, time and threads (2026-12-02):** moved. `timeGetTime`, `GetTickCount`, `Sleep`, the multimedia timer (the engine's MIDI timer), threads, critical sections, events, thread-local values, atomics, the date and time. None of these is called directly any more, outside the platform layer.
* The state log's virtual clock (`TESTING.md` section 3) no longer patches our module's import of `timeGetTime`: the game logic asks its own clock (`iso_time_ms`, in `statelog.c`), which is the virtual one in tests. Only the game logic's: the engine's timers keep real time, as in the reference runs (in the native program the modules share one platform layer, so a layer-wide override would have changed the engine's timing too). The original's import is still patched in the shell, for the reference runs.
* ISO's wait for its network thread to end spins on the thread's exit code, as the original does.

**Subsystem 2, files and settings (2026-12-02):** moved; the Windows implementation is again a thin wrapper each.
* Files (`CreateFile` and the rest), finding files, attributes, deleting, the current and Windows folders, the environment and drive types.
* Windows' `mmio` functions, which the modules use for most of their files (about 400 calls), including the RIFF chunks of wave files. A `PlatChunk` is laid out like `MMCKINFO`.
* `.ini` files (`GetPrivateProfile*`) and the registry functions the scripts can call, plus the display mode read from the registry.
* Failures are NULL handles instead of `INVALID_HANDLE_VALUE`. Smacker maps its videos through the layer.
* No engine export passes a file handle to the game logic, so the shell's all-original runs never mix our handles with the original's code.
* Left for later subsystems: `GetModuleFileName` (modules), the wallpaper's registry and profile writes (the rest).
* For the POSIX implementation: the path layer (see below) (backslashes, case, drive letters), our own `mmio` (unbuffered reads and writes give the same files; `mmioAscend` as Wine's, without a pad byte), `.ini` files (one without a folder lives in the "Windows folder", which becomes the game's settings folder) and the registry (a small settings file).

**Subsystems 3 and 4, the original files and modules (2026-12-02):** moved. Unlike the others, this part is our own code on every system, not a wrapper:
* `src/platform/peimage.c` maps `Rtlib32_orig.dll` and `ISO_orig.dll` as Windows' `LoadLibraryEx(DONT_RESOLVE_DLL_REFERENCES)` did. The sections go to the preferred base if it is free, else anywhere, relocated. Each section gets the loader's protection, except that code is only readable: a jump into it faults.
* Resources are found in the mapped image. `plat_image_string` is `LoadStringA`: Windows-1252, cut to the buffer.
* The engine's cursors and icons are made from those resources (`rt_resicon.c`, the group's best entry for the system size), still with Windows' cursor functions until subsystem 5.
* The engine's window class and window used the mapped original as their instance; a mapped image is no module to Windows, so they use our `Rtlib32.dll`'s handle instead.
* `plat_module_path` knows the mapped images too (the engine finds the game folder by its original's path), and plugins load through `plat_module_load`.
* Unlike Windows' mapping under Wine, ours really makes the original's code non-executable. That found one call our ISO.R32 still made into the original's code since step 3a: `IsoVTilePos` (0x100aed6a, from a screen point to its map cell) went to the original's function instead of ours. It now goes through `FN()` like every other original function address, which leads to ours.
* Checked by `tests/platform/imagecheck.c`: it maps each original with Windows' loader and with ours, and compares the whole image, every resource and every string.
* Left in the shell: the state log's patches of the original's code (test-only).

**Subsystem 5, the window, messages and input (2026-12-02):** moved.
* The engine's language for events stays Windows': message numbers, key codes and how a message packs its two values (`PLAT_WM_*`, `PLAT_VK_*` in `platform.h`, checked against Windows' own at compile time). The engine, the game logic and the scripts all speak it, and the original's data stores key codes. The SDL implementation will turn its events into these messages.
* The window: its class (procedure and icon) and the full-screen window, showing, title, client area and screen points, the foreground and active window.
* Messages: posting, sending, looking into the queue (the game logic drops piled-up mouse moves and key presses that way), the default procedure, quitting. Window procedures can be replaced and chained: the game logic does that to the engine's window, and so do the engine's screensaver, wallpaper and kiosk run modes. The old procedure is kept in the original's data, 4 bytes.
* The keyboard's state, the mouse (position, moving it, capture), the cursors (the system's, and the engine's seven made from the original's resources), the joysticks and their calibration, the clipboard (the network dialog copies the host's address and pastes one).
* Left for later subsystems: painting and redrawing the window, its device context and the screen size (6); message boxes, and the run modes' dealings with other programs' windows (9).
* Checked by `tests/platform/windowcheck.c`: posting, peeking by window and range, sending, chained procedures, and the clipboard (also text that another program put there, and text cut to the buffer).

**Subsystem 6, display, part 1 (2026-12-03): the unused GDI paths dropped.** A traced game (the videos, the menus, Human mission 1) showed that with DirectDraw on, as by default, the drawing loop makes no GDI call at all. GDI only sets up (the palette, the screen size, the screen bitmap's memory) and paints the window. The paths that never ran were dropped rather than moved, because the SDL build cannot have them. Dominion uses none of them (`HIDDEN_AND_UNUSED.md`):
* printing a bitmap and drawing a file's icon into a bitmap (two script built-ins, which now return 0), and device bitmaps made into sprite bitmaps (`RtDeviceBitmapToDibData`, now returns 0). The palette colours a script asks for stay (`rt_color.c`);
* the engine's text objects (resource type 0x15, Windows fonts drawn into sprites, with editing): none is ever loaded. Their three script commands and `RtSetText` fail as they did without a text object; giving the edit focus to none still succeeds, because Dominion's menus do that (a first try that failed it stopped every menu click);
* the game logic's debug views drawn on the window with GDI (the path sectors, the patrol legs, the crosses; the crosses themselves are still recorded), and the map editor's capture map (`IsoMap2Bitmap`, now does nothing);
* switching the desktop's display mode (never called).
Still to come in part 2: the windowed mode's drawing (and its drag box), the zoom, and the screen grab of the wallpaper (subsystem 9).

**Subsystem 6, display, part 2 (2026-12-03): moved.** The display goes through the platform layer in DirectDraw's terms, which the engine and Smacker are written in: a display taking the screen in a mode (cooperation, modes, video memory), the flip chain and offscreen surfaces, locking (pointer, pitch and, for Smacker's 16-bit videos, the colour masks), colour fills and copies, flips, lost surfaces, and palettes. Results are DirectDraw's codes. On Windows each call is the DirectDraw call it replaces; the SDL implementation will keep the surfaces in memory and show the front one.
* What stays of GDI is small and also goes through the layer: the desktop's size and depth, the system palette (the 20 colours Windows keeps; the engine copies them into its palette), the window's drawing origin (mouse positions are turned into the engine's coordinates with it), invalidating, painting and filling the window, scrolling it (the screen shake), and the window's own GDI palette. The engine keeps that palette in every mode, and fading and colour changes depend on it, so it is kept as an object; the SDL implementation shows the DirectDraw-style palette instead.
* The **windowed mode** (`AllowDirectDraw=0` in `DOMINION.INI`, or `DirectDraw=0` in the game's `Dominion.ini`) was dropped: it was GDI throughout (copying the screen bitmap to the window, scrolling and clipping on the window's DC, the game logic's paint hooks and drag box), and on today's true-colour desktops its colours were wrong anyway. Both settings now give the full-screen mode. The SDL build will have a window mode of its own, scaling the whole frame.
* The engine no longer keeps a device context: its DC fields hold the window (`RtGetDC` returns it). The screen bitmap's pixels before the first display mode, a GDI DIB section in the original, are plain memory.
* `UseDDraw1` (DirectDraw's first interface for old drivers) uses the same object: the platform layer has one.
* Never called and dropped: a display-mode callback and a function freeing the DirectDraw state, both left over in the original.
* Left for subsystem 9: the wallpaper run mode's GDI (its rubber band and screen grab), which now takes the window's own DC itself.

**Subsystem 7, sound (2026-12-03).** Part 1: the engine's own sound system was dropped. A trace of a mission showed only device probing: no wave, MIDI or CD device is ever opened, and no sound is made (`HIDDEN_AND_UNUSED.md`). About 3,700 lines went: the `waveOut` mixer, the MIDI sequencer and its file reader, CD audio over MCI, the resampler, and the reader of MIDI and wave resources for it. Its exports stay as stubs (`audio.c`) that report what the original did without a device: no sound made, nothing playing, volume 0. What is left does work: the per-frame service hook `WAVEPLAY.R32` uses, and the random seed the library set at its start (the scripts' random numbers depend on it). The tests comparing the MIDI preparation and the resampler with the original's went with them.

Part 2: moved. All of Dominion's sound goes through the platform layer in DirectSound's terms, which `WAVEPLAY.R32` (the effects and the music from ripped CD tracks) and Smacker (the videos' sound) are written in: a device, the primary buffer (the master volume and pan), and sound buffers of PCM that play once or looping, are filled by locking a part (a ring that may wrap), report their play position, and have volume, pan and frequency. On Windows each call is the DirectSound call it replaces; the SDL implementation will mix the buffers itself. `DSGetObject`, which the menu script passes on to Smacker, returns the layer's device.

**Subsystem 8, sockets (2026-12-03):** moved. Only our multiplayer module (`net.c`, the DirectPlay replacement) uses the network. The layer is shaped by what it does rather than by Winsock: TCP streams connected with a timeout or accepted, tuned for games (no delay, a 10 s send timeout); UDP with broadcast for the LAN search; waiting until some sockets can be read; looking up a name, this machine's addresses, and the address it would use towards another (no packet is sent). Addresses are in network byte order, ports in host byte order. The POSIX implementation will use BSD sockets.

**Subsystem 9, the rest, part 1 (2026-12-04): Windows' helpers.** About 600 calls moved.
* Windows' string helpers became our own code (`src/common/strfmt.c`): `wsprintfA` and `wvsprintfA`, `lstrlenA`, `lstrcpyA`, `lstrcpynA`, `lstrcatA`. The formats come from the original's data and the scripts too, so ours follows user32's rules exactly: flags, width, precision, the size prefixes, all its types, the 1024-character limit (and the count of 1024 it returns when it cuts), a negative `lstrcpynA` count copying everything. So do the rectangle helpers (`SetRect`, `OffsetRect`, `InflateRect`, `IntersectRect`, `UnionRect`, `PtInRect`), named `rc_*` since the engine has a `rect_intersect` of its own.
* `tests/platform/strcheck.c` compares them with user32 under Wine: 104,448 checks, all equal. Left out: `#` on a decimal number, where Wine's user32 counts a `0x` it never writes and copies the number's terminating 0 and a stale byte; Windows doesn't, nor does ours, and no format of the game uses it.
* Through the platform layer: the heap (`LocalAlloc`, `GlobalAlloc` and `HeapAlloc` alike: the engine's moveable global memory was always kept locked, so a heap block does the same), debug output, message boxes, the locale's text comparison (`lstrcmpA` and `lstrcmpiA`: Windows' word sort, which the scripts' string comparison returns; a traced game calls it) and lower case, whether memory can be read (the blitter's stray-row check), and what the modules ask about the system: the system colours, the memory status, the processor type, the Windows version, the user name, the last error's text.
* `RedrawWindow` with only `RDW_NOERASE` (after a display mode change) was dropped: it neither invalidates nor paints. The engine's `SetErrorMode` around loading a plugin moved into the layer's module loading.

**Subsystem 9, part 2 (2026-12-04): the engine's Windows desktop features dropped.** Dominion uses none of them, and a native build couldn't have them (`HIDDEN_AND_UNUSED.md`):
* run mode 1, the "Living Wall Paper" (`/w`): the window kept behind all others, the screen grabbed into a `.bmp` in the Windows directory and made the desktop wallpaper, closing another copy. Its rubber band was on in every mode: in the shipped game, Ctrl+Shift+dragging in the menus set the Windows wallpaper (tested under Wine). The script command that saves a resource as a file no longer makes it the wallpaper afterwards. The name of the frame captures' files (`capture_name`, for `RtCaptureFrame`) stays;
* run mode 2, the kiosk (`/k`): closing the window logged Windows off;
* launching another program from a script and watching its windows; the script built-ins that add a Windows atom and that count the game's windows. Launching fails as with no command, the count says this is the only copy.
* The `/w` and `/k` switches are ignored; `/s`, the screensaver mode, stays.
* What is left of Windows in the modules is `windows.h` itself and its types, and the state log's patches of the original's code (part 3).

**Subsystem 9, part 3 (2026-12-04): `windows.h` out of the modules.** Stage 2 is complete: no module includes a Windows header or calls Windows; only the platform layer's `win32/` does, and the test-only ISO shell around the original (`hooks.c`, `crtcheck.c`) and the launcher.
* The Windows types, structures and constants the modules use are our own definitions (`src/common/wintypes.h`): the integer types, `RECT`, `POINT`, `SIZE`, the bitmap and palette structures, `WAVEFORMATEX` and a few constants, with Windows' sizes and layout since the original's data and files hold them. Handles are only passed around, as pointers. `SEEK_SET` and the rest come from `stdio.h`.
* `DebugBreak` (the engine's check on a sprite drawn from outside its bitmap) goes through the layer.
* The state log's patches of the original's code (the tick call, the clock import and the display loop's entry, for the reference runs) moved into the shell (`hooks.c`); ISO.R32 has empty ones. The flag telling the two apart went with them.

### Stage 3: the SDL3 implementation and the native build
A second implementation of the platform layer, on SDL3 and POSIX. Then:
* a native 32-bit Linux build: one executable with every module linked in. It needs `SDL3-devel.i686` and `glibc-devel.i686`;
* the same code built for Windows with SDL3, which can later replace the Windows implementation;
* tests: the same harness (a hidden X display, `xdotool`, the state log) runs the native build. The original stays the reference under Wine. A two-player match of the native build against the original under Wine checks that both compute the same battle across platforms.

**How it is built:** `cmake -B build-linux -DCMAKE_TOOLCHAIN_FILE=cmake/linux32.cmake`, then `cmake --build build-linux`: the program `build-linux/src/launcher/dominion`. It needs `SDL3-devel.i686`, `glibc-devel.i686` and `libatomic.i686`.
* **One program.** Each module is compiled as before and linked into one object (`dom_native_module` in `CMakeLists.txt`), in which only the exports another module calls stay global; everything else is local to the module, so the modules' own names (each has its `DllMain`, `RtLibInit`, `g_orig`, C library functions) don't meet. The program links them all.
* **Modules by name.** `tools/mkmodule.py` makes each module's name table from its `.def` file: the exports as Windows names them (also the C++ names), their addresses, the module's `DllMain` and the modules it imports from. `plat_module_load` finds a module by its file name and runs the `DllMain`s as Windows' loader does; `plat_module_symbol` is `GetProcAddress`. The game logic's calls through import table entries (`__imp__Name`) get those entries too.
* **The same code generation as the Windows build:** the same gcc (16.2), x87 floating point, `-malign-double` and `-mms-bitfields` for the modules' structures (the platform layer keeps the system's ABI, for SDL and the C library), 53-bit x87 precision at the start and in every thread (Linux starts at 64), and `-fno-delete-null-pointer-checks` (glibc's headers would let gcc assume what the original doesn't). `wintypes.h` spells `__stdcall` and `__cdecl` for gcc, and `ASM_SYM` writes a C name in assembly (Windows puts `_` before it). The modules compile as they are.
* **The layer on POSIX** (`src/platform/posix/`): time, timers, threads, locks and events (pthreads; a wait can watch several events), memory, the modules; files, with the game's Windows paths mapped as Wine does (relative paths stay relative, the game folder is the current directory; `Z:` is the root, `C:` the settings folder `~/.local/share/dominion-sog3`, which holds `C:\windows\Dominion.ini`; each part of a path found ignoring case; a search lists in NTFS's order); the registry in an `.ini` file; the system's answers as Wine gives them (Windows 8's version, a Pentium, the memory capped at 2 GB, Wine's colours).
* **Shared, and checked against Windows:** the `.ini` functions (`src/platform/ini.c`) and the locale's text comparison (`src/platform/textsort.c`) are our own code on the layer, also compiled into the Windows tests. `inicheck` compares the `.ini` functions with Windows' on a file full of odd cases (spaces, quotes, `;`, lines without `=`, sections without `]`, LF line breaks, no final line break), with every buffer size, and after a series of writes: 10,877 checks, all equal. Writing changes only the line concerned, as Windows does; Wine rewrites the whole file in its own form, so the check compares what the files say. The comparison uses Windows' own sort weights (`tools/mksorttable.py` from `tests/platform/sortdump.c` under Wine) and compares level by level as Windows does; `strcheck` compares it with `lstrcmpA` and `lstrcmpiA`: 1,897,635 checks, all equal.
* Unused by the modules and dropped from the layer: the RIFF chunk calls of mmio.

**The layer on SDL3** (`src/platform/sdl/`), shaped by a trace of the Windows build under Wine: `-DDOM_PLAT_TRACE=ON` (`tools/plattrace.py`) links every module through wrappers (GNU ld's `--wrap`) that write each call of the layer with its arguments and result, and every message that reaches a window procedure, to `$DOMINION_PLAT_TRACE`; the same trace of the native build shows where it behaves differently.
* **Window and messages:** one full-screen window on a virtual 640x480 desktop (the test display's), scaled into the real window with black borders, without smoothing (`$DOMINION_WINDOWED=<scale>` for a window). Our own message queue behaves as Windows' does: posted messages first, then `WM_QUIT`, then input, then `WM_PAINT` while the window needs painting; mouse moves waiting in the queue are merged, and `WM_SETCURSOR` comes before each mouse message. Making the window sends what Windows sends a new visible window, in its order; gaining and losing the focus sends the activation messages; the default procedure closes on `WM_CLOSE`, Alt+F4 and the window's close button, and erases the background. Keys are Windows' virtual keys and a PC keyboard's scan codes; Alt makes them `WM_SYSKEY*`; `TranslateMessage` gives `WM_CHAR` by the keyboard layout (Windows-1252); double clicks within 500 ms and 4 pixels. Cursors and the icon come from the original's resources. The clipboard converts to UTF-8. No joystick (the reference runs have none either).
* **Display:** DirectDraw's model in memory: flip chains whose memory rotates on a flip, offscreen surfaces, palettes; the front surface is shown through its palette (8 bits) or as RGB 5-6-5 (16 bits, the videos). Before the display takes the screen the window shows the desktop's picture, which the window's GDI fills draw into. The answers are Wine's: the screen's caps follow the mode, a GDI palette's realizing changes nothing, the system palette is Windows' 20 static colours, `CreateSurface` leaves the pitch 0, surfaces are never lost. A flip waits for the screen's next refresh (60 Hz), as DirectDraw does on a real screen; `$DOMINION_NO_VSYNC` makes the frames come as fast as they can, as under Wine on the hidden test display.
* **Sound:** DirectSound's model, mixed by our own code into SDL's stream: buffers of 8- or 16-bit PCM that play once or looping at their own frequency (resampled linearly), volume and pan in 1/100 dB, the primary buffer's acting on the whole mix; a buffer's play position advances as the mix takes from it, for the modules that stream into one.
* **Sockets:** BSD sockets doing what the Winsock code did; waiting with `poll`; no `SIGPIPE`; this machine's addresses from its network interfaces.
* The modules' own `memcpy`, `memset`, `memmove` and `memcmp` (`minicrt.c`) are linked into each native module too, as on Windows: their exact behaviour, not the C library's.

**Playing:** full screen by default; Alt+Enter switches to a window and back, remembered in a section of our own in `Dominion.ini` (`[Remastered]`: `Fullscreen=1`, `WindowScale=2`, `Scale=fit` or `integer` for whole pixels). Only one copy runs with the same settings folder (a lock file in it). A plugin the engine looks for as a file before loading it is there when it is linked into the program, so a native install needs no module files. On Windows the game's Windows folder (its `Dominion.ini`) is `%LOCALAPPDATA%\dominion-sog3\windows` when that exists (the installer makes it), else the Windows folder as before.

**Tests:** `tools/xvfb_session.sh` runs the native build instead of Wine when `$DOMINION_NATIVE` names it (on the same game folder, its C: drive in `$DOMINION_HOME/native_c` with the prefix's `Dominion.ini`, silent sound, no vsync), so every test script runs it unchanged.

**Across platforms:** `tests/game/mpstate.sh` takes `n` for the native build (`no`: native hosts, the original under Wine joins; `on`: the other way round). The chain match: no faults either way, host and joiner differ only in the usual window (1820-1834 and 1812-1826, 9 ticks), and agree at the end, as between two Windows games.

**Saves across platforms** (`tests/game/savecheck_native.sh`, after `savecheck.sh`): the original loading a native save agrees with the original loading its own up to tick 3550, the native build loading the original's save up to 2375; the control, two original saves loaded by the original, up to 2053. The native build against our Windows build in a match (`np`, `pn`): the usual 9-tick window, the end agrees.

**Windows with SDL3** (`-DDOM_WINDOWS_SDL=ON`, with `mingw32-SDL3`): the same SDL layer on Windows, with Windows' own system half (files, threads, sockets). Since the modules stay DLLs there, the layer is one `platform.dll` they all share (one window, one queue); the launcher is the native program's start. It runs. **It is the Windows release from v1.0.1 on:** current Windows lists no 8-bit display modes to DirectDraw (it emulates them only for programs it recognizes), so the DirectDraw build stops at "640 x 480 is not supported by your video card" on Windows 10 and 11, as the original does without compatibility settings; under Wine, where the tests run, the modes are there. The Windows-API layer stays the reference the tests compare against under Wine. Its `statecheck` under Wine (`tools/install_modules.sh "" build-wsdl`) needs `DOMINION_NO_VSYNC=1` and `SDL_RENDER_DRIVER=software`: drawing through Wine's Direct3D on the test display is slow enough that the engine's real-time timers drift from the game (ticks 656 with it, 123 with vsync as well); with both, 970, 970, 989, 847, as every other build.

**Status (2026-12-04):** parts 1 and 2: the layer is complete and the native program plays: the menus, the videos, the missions. **`statecheck` on the native build: equal to the original's runs up to ticks 970, 970, 989 and 847**, the same as our Windows build under Wine, as far as the original's runs agree with each other. On the way: with frames held to 60 Hz (or to SDL's vsync) a game tick took 50-70 ms of real time against Wine's 6 ms on the test display, and the engine's real-time timers made a hit land two ticks early (tick 123); the trace, a dump of the game logic's data and its random state showed everything else the same.

## Risks
* **Timing:** some of the game logic runs per displayed frame. A native build paces its frames differently, which can change when things happen. The virtual clock of the state log keeps the tests exact; for play, the frame pacing has to follow the original's.
* **DirectDraw's details:** palette animation, 8-bit modes, page flips, GDI drawing on surfaces.
* **The order of window messages** the engine relies on, now in our own queue.
* **Keyboard layouts and key codes.**
* **Sound latency and mixing,** compared with DirectSound.
* **Small differences between Winsock and BSD sockets.**
