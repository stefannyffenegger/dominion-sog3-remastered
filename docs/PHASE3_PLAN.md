# Phase 3 plan: a "Definitive Edition"

Written 2026-12-14, after Phase 2 (1.4.0). The background is `PHASE0_ANALYSIS.md` (Phase 3) and `PHASE3_UPSCALING.md` (what there is to upscale, the routes, the models).

## Decisions (user, 2026-12-14)
* **Order:** the HD renderer first, then the art pipeline, cutscenes, the interface, sound.
* **HD art reaches players in two ways.** Everyone gets a live upscaling filter computed by the game (an algorithm, no assets, nothing to publish). The AI pipeline is published as scripts: each player builds an HD pack from their own copy of the game. Upscaled art is derived from the original and is not published with the remaster.
* **GPU:** the AI models run on the user's other PC (it has a GPU); this machine (Intel graphics) writes and tests the scripts and the game side.

## The ground rules
* **Classic stays exact.** The game logic is untouched; HD is only another way to draw the same frame. A classic/HD switch, and the state checks (`TESTING.md`) still compare classic runs with the original.
* **Fallbacks everywhere.** An asset without an HD version is drawn from the original (filtered). A missing pack, a bad file or an old PC gives the classic picture, never a crash.
* **Same files on Windows and Linux.** Packs are plain folders of PNG files with a small manifest; the game reads them the same way on both.

## Step 1: the frame filter (a quick first win)
**Result (2026-12-15): dropped.** MMPX (branch `phase3-filter`, kept unmerged) and xBRZ (tried offline) were tested on the first mission at 1080p. MMPX makes too little difference on this art; xBRZ rounds the units but turns the dithered terrain into a wormy pattern. Neither is worth its cost, and step 2 draws assets without a filter.

The finished 8-bit frame is scaled to the screen already (`Zoom`, `Scale`). Add filters to that step, chosen in `[Remastered]` (`Filter=none|xbrz|scalefx|...`): edge-aware pixel-art scalers (xBRZ, ScaleFX, HQx families) at 2x-4x, computed per frame on the CPU, or later in a shader.
* Cheap to build (the frame is already converted to 32 bits for SDL), works for the battle, the interface, the menus and the cutscenes at once.
* Its limit: it sees the composed frame, so sprite edges blend with the ground behind them and the shroud's edges. Good enough to judge which filter suits the art; step 2 does it per asset.
* Measure the cost at 1920x1080 and 2560x1440 on this laptop; a filter too slow on the CPU moves to an SDL GPU shader.

## Step 2: the HD renderer
The engine draws everything through our code: the drawing pass (`draw.c`) redraws dirty rectangles into the 8-bit screen bitmap with the tile blitters (`tileblit.c`), the sprite merges (`blit.c`: plain, run-length, colour map, shadow, effects) and the overlays. The HD renderer draws the same calls a second time into a true-colour buffer at 2x (later 3x or 4x), beside the 8-bit one:
* **Each blit has an HD twin.** A tile, a sprite cell or a bitmap is looked up in the HD pack by its resource id and cell; found, its HD image is drawn at the doubled position; not found, the original cell is drawn with its pixels doubled (exactly the classic picture).
* **The palette tricks become per-pixel operations:**
  * Team colours: the original's colour map remaps a range of palette indices. An HD image carries a team-colour mask (exact, taken from the original cell's indices), and the renderer tints the masked pixels with the player's colour.
  * Shadows, shading and effects (fog, "being built", damage looks, the blend and effect tables of `SpriteSetBlitFX`): derived from the original's tables as brightness and blend factors per index range, applied to the HD pixels.
  * Palette animation (if the game cycles colours anywhere, e.g. water, energy wells): the original cells keep an index plane in the HD buffer for those pixels.
  * The shroud and the tile overlays: drawn as their own layers.
* **Presenting:** the HD buffer replaces the 8-bit frame in `plat_display.c`; `Zoom` is then in HD pixels (2x art at zoom 2 shows the same part of the map as today, sharper).
* **Verified replay (the design, 2026-12-15).** Not every writer of the 8-bit picture can be twinned (text, lines, the shroud, the panel, the ISO engine's own draw procedures write it too). So the platform keeps a twin at 2x of every DirectDraw surface and of the terrain bitmap, replays its own surface operations (copy, fill, scroll, flip) on the twins, and the blitters replay each operation into the twin found by the destination's address (which covers the screen bitmap inside the locked back surface). The twin also keeps the palette index each pixel should have; when the frame is presented, every pixel whose 8-bit value differs from it was written by something not replayed and is shown from the 8-bit picture, doubled. Nothing can go missing; the mismatch count names the writers still to twin.
* **Milestones.** M1: the twins and the surface operations, blits replayed as their touched area doubled, the HD frame presented with the check: identical to the classic picture doubled, with the mismatch counts. M2: the blits replayed from doubled sources through the same blitters at 2x (positions, flips, clipping, colour maps, effects): still identical. M3: true colour and the first assets from a pack.
* **Status.** M1 and M2 done: no pixel repaired in the menus and the first mission. M2 replays run-length coded sprites only; plain bitmaps (menu pictures, text layers) and the terrain stay doubled 8-bit, since the plain merge's effect-pixel quirks can't be repeated from a doubled source. M3 (first part) done: a colour layer per twin, packs and the export; terrain tiles in packs too.
* **Packs (M3).** `DOMINION_HD_EXPORT=<dir>` writes every sprite the game draws as `<name>.png` at its original size (shadow pixels as half-transparent black, written once the palette has settled, not during a fade); `DOMINION_HD_PACK=<dir>` replaces a sprite by `<dir>/<name>.png` at exactly twice its size. The name is a 64-bit hash of the sprite's size and pixels, so a sprite is found wherever the game loads it from. The replacement goes into the twin's colour layer, cleared by any later write to the twin's indices; shadows are the renderer's (2026-12-26): the colour layer is darkened evenly, by the shadow table's mean (by half where the game dithers its shadows), within an outline made from the original's shadow pixels and smoothed at 2x (`plat_hd_shade`); the 8-bit picture keeps the original's; team colours: a replacement is recoloured once per team's colour map and kept (`team_image` in `sdl/plat_hd.c`): each of its pixels takes the colour change of the original's pixels around it (5 x 5), those most that have its colour, so trims change evenly and their edges stay (at most 96 MB kept; 1-2 ms for most sprites, 37 ms for the largest seen). Since 2026-12-26 a replacement's own outline counts, not the original's: where it is transparent, what was under the sprite shows, and it may draw past the original's pixels within the sprite's box, so outlines are smooth. A pack's sprites hold no shadow (a shadow in them would be drawn over the game's).
* **Terrain tiles in packs.** A tile (a 64 x 32 diamond) is exported and replaced like a sprite, its name a hash of its pixels, its replacement 128 x 64 (outside the diamond unused). The tile blitters are kept as they are, quirks included: they write past their clip and past a row's end. So the tile's box is kept before each blit, and after it every pixel that changed is taken, and so is every pixel of the diamond within the clip that shows the tile; a write past a row's end gets the colour of the row's nearest pixel. The shroud's fill of a whole tile goes the same way. A pack's tiles should be scaled within a lattice of their neighbours (a test pack used the tile itself all around), or their edges show. Found on the way: a sprite merge sometimes asks for one row more than the sprite has; the blitter then decodes a row from whatever follows the sprite, and the replay now draws only the real rows. Frame time in the first mission at 640 x 480: 9.2 ms in HD without a pack, 12.1 ms with a pack of all its sprites and tiles (tiles 1.2 ms, sprites 1.6 ms).
* **Checks:** an HD run's 8-bit frame must stay identical to a classic run's (the twin draws, it never changes the original); screenshot pairs for the art; frame time on this laptop at 1080p.
* Later, if needed: the blits as GPU sprite batches (SDL GPU) for 4x art, smooth zoom and high refresh rates. The design above keeps that open: the twin calls are a draw list.

## Step 3: export tools and the HD pack format
Needed by step 2's lookups and by the AI pipeline (Phase 0 item 3, never done):
* **Status.** `tools/hd_export.py GAME_DIR OUT_DIR` exports every run-length coded sprite of DOMINION.bin, every tile of the four tile sets and the fog masks (47,199 assets, about a minute) as `<name>.png`, named as the game names them (step 2, packs), with `manifest.json` (source, resource id, size, palette, animation). A sprite's palette isn't stored with it: of the three in DOMINION.bin (the game's, the menus' and a third), the battle's sprites (ids 5200-54999 but the mouse pointer) get the game's, and of the others each animation (a run of consecutive ids) the one under which its neighbouring pixels differ least (until 2026-12-26 that rule was used for all, and gave rocks, fence lights, shadows and player markers the menus' colours); checked against the game's own export of four missions and the menus: 770 of 772 identical, the other two small panel sprites. A tile that several tile sets hold is listed once, its other places under `also`. `--game-export DIR` takes the game's colours where it has them. Not exported: plain bitmaps (packs can't replace them yet) and sprites made at run time (text labels).
* `tools/export`: every sprite cell (with its offsets, team-colour mask and shadow mask), tile set, interface bitmap, font, sound and video, from the game's own files, through our decoders (bit-exact already). Output: PNG strips per animation and a manifest (resource id, cells, offsets, size).
* The pack format: `hd/<pack>/manifest.json` and PNGs by resource id; the game loads packs from `hd` in the game folder or a full path (`[Remastered] HDPack=...`, done 2026-12-26, `INSTALL.md`; `Zoom=auto` stays as it is with a pack: the user prefers the wide view). `DOMINION_HD`, `DOMINION_HD_PACK` and `DOMINION_HD_EXPORT` stay for tests.
* A viewer page (HTML, opened locally): original and pack side by side per asset, for judging.

## Step 4: the AI pipeline (run on the GPU PC)
Per `PHASE3_UPSCALING.md`, sections 4 and 5:
* A bake-off first: five sprites (a soldier, a vehicle, two structures, an effect), one tile set, three cutscenes; faithful upscalers (the Real-ESRGAN family, models trained on pre-rendered game art) against generative ones; judged in the viewer for fidelity, stability across cells and facings, and team colours.
* **First bake-off (2026-12-26), on this laptop (Intel UHD 620).** `tools/hd_pack.py` builds a pack with any 4x model of realesrgan-ncnn-vulkan (Vulkan: any GPU), `tools/hd_testset.json` names the test set, `tools/hd_viewer.py` writes a page with the originals and packs side by side. Judged in Human mission 7 (structures, soldiers, a vehicle, snow).
  * The small model `realesr-animevideov3` (1.2 MB) already gives clean edges and faithful shapes: the 151 battle assets of that view in about 30 s, most of it the model. `realesrgan-x4plus` looks a little finer on a structure but takes about 20 times as long here: one for the GPU PC. `4x_NMKD-Siax` keeps the dithering as texture.
  * **Dithering** has to go before the model sees it: it makes texture out of the checkerboard, and at tile edges, where the pattern breaks, visible seams. The builder averages neighbours of like colour first.
  * **Tiles** are scaled among the neighbours the game's maps give them most often; the snow shows no seams.
  * **Team colours** first speckled, tinted by each original pixel's ratio (a map gives neighbouring palette entries quite different colours); solved in the renderer (step 2, packs), so packs need no mask. Checked in mission 7 with the player's side in green, blue and turquoise through the game's own colour change, against the original art in blue.
  * **Fades** (2026-12-26): the engine fades a screen by its palette; the colour layer keeps full colours and is faded by the same step when shown (`plat_hd_fade`). Checked with the engine's fade held at half in mission 7: 99.66% of the pixels exactly half the unfaded frame's, the rest what moved or blinked.
  * **Speed** (2026-12-26): the colour layer's work is queued in order and painted once a frame by all cores, each on strips of rows of its own (`hd_parallel`, `plat_hd_flush`; `DOMINION_HD_THREADS` for tests). Where the screen has no room for 2x (`Zoom=1`), the twins are kept at 1x and take copies of the replacements averaged to half their size (`plat_hd_halve`): a quarter of the data, and smoother than the nearest pixels shown before. Mission 7, 1920x1080, software GL on Xvfb, a 2018 laptop (i7-8565U): 17 frames a second before, 46 now, 85 without a pack; without the step to the screen 13 ms a frame, and that step takes 2.6 ms on its UHD 620. Checked by drawing each frame with the old code too: at 2x every pixel the same; at 1x against the old frame averaged, under 0.07% of the pixels off by more than 1 (of 255), 0.0014% by more than 8. The modules' own `memcpy` (`common/minicrt.c`) goes byte by byte: not for bulk copies.
  * **Effects** (2026-12-27): sprites drawn with an effect (`SpriteSetBlitFX`) use their replacements too. 1, see-through (smoke trails, the wells' glow, hidden shots, units being built): half and half, as `clut40.dat` has it. 2, light (the flash under a destroyed vehicle, sprites 53077-53090, whose indices 2-6 are levels): what lies under it is made brighter by a smoothed mask (`plat_hd_light`). 3, brighter (structures): by the row's gain. The gains (1.18-1.51) are measured from `blut.dat`. Explosions are plain merges and had their replacements before. Checked by forcing each effect in mission 7, beside the original's art; not yet seen in a real battle.
  * **Windows** (2026-12-29): the `DOM_WINDOWS_SDL` build plays in HD with the full pack under Wine 11.23, close and wide view; mission 7's picture is the Linux build's but for the moving parts. About 0.5 GB of memory. Not yet run on real Windows, nor timed. Found there: without a sound device the first sound effect crashed the game (`waveplay.c`, `play`); it plays on in silence now.
* **3D trial (route B, 2026-12-26).** `tools/hd3d/isoscene.py` sets up the game's view in Blender (orthographic, 30 degrees, one unit a pixel, light from the left); `human_generator.py` models one structure (47873) by script, from its sprite alone. It fits the original's place and outline closely and renders in seconds on the CPU at any size, with real detail the upscaler can't give. Against it: every structure has some 12 states (three or four scaffolds, two damage states, outlines, the finished one) and separate sprites on top (window lights, chimney, ground), which must all be modelled together, or, as in the trial, the lights sit beside the windows; and the look drifts from the original (cleaner, different small parts). So: upscaling for everything, 3D as a later option for single structures.
* Then the full run as scripts: export, upscale per animation strip, rebuild the masks, check tiles for seams, write the pack. A player runs one command (`build_hd_pack`) with a GPU; its settings, model names and checksums are published, not its output.
* Route B (3D models rendered again, the Age of Empires DE way) only for the assets where the upscalers fail, structures and vehicles first.

## Step 5: cutscenes
77 Smacker clips, 61 minutes at 320x200 and 15 frames a second.
* Playback of a replacement: our Smacker player gets a second decoder for a modern file (a small, dependency-light codec library, e.g. MPEG-1 via `pl_mpeg`, or AV1/VP9 if quality needs it); the original plays where none is found. The step 1 filter already improves the originals.
* The pipeline (export, de-dither, upscale 4x, optional 30 frames a second, encode) joins the step 4 scripts.
* Subtitles: speech-to-text drafts (Whisper-type) corrected by hand, shown with the overlay we already have (`plat_overlay_set`); our own text, so publishable.
* Decide once: 4:3 (as on 1998 screens) or the pixel shape of the files.

## Step 6: the interface
* The interface panel at 1080p, 1440p and 4K: drawn from HD art (by hand or upscaled and cleaned), at a size that fits the screen instead of the largest classic video mode.
* Fonts: a matching outline font for the bitmap fonts.
* Modern additions: a larger minimap, tooltips with costs, a queue display. Each one a switch, classic stays.

## Step 7: sound
* Effects and voices: audio super-resolution as part of the pipeline (judged by ear, the originals switchable).
* Music is already ripped from the CD; nothing to do unless remastered music is wanted.

## Order and size
| Step | What | Size | Needs |
|---|---|---|---|
| 1 | frame filter | days | nothing |
| 2 | HD renderer, per-asset filter | weeks | step 1's filter |
| 3 | export tools, pack format, viewer | a week | nothing (can go with step 2) |
| 4 | AI bake-off, then the pipeline | weeks, mostly GPU time | 3; the GPU PC |
| 5 | cutscenes | a week of code, GPU days | 3, 4 |
| 6 | interface | weeks | 2 |
| 7 | sound | days | 3 |

Each step ends in a release that plays like the one before with HD switched off.
