# The map editor (Phase 2)

Decided with the user (2026-12-13): the first version makes **skirmish and multiplayer maps**
(map size and tile set, terrain, trees and rocks, energy wells, start places for 2-8
players), saved as `N_Name.wxm` + `.sdc` so that they appear in the Multi Player and
SKIRMISH map list. It is built **inside the game** (an entry in the menus, the game's own
map display, the original's file code). Missions (`.wxp` with units, objectives, AI rules
and a briefing) can come later.

## What the original left

* **No editor to unlock.** `DOMINION.bin` imports the editor's functions
  (`IsoMapEditDisplayLoop`, `EDITPATH_*`, `IsoSaveScenario`, `IsoSaveSDCFile`,
  `IsoAutofillMap`, `IsoSetTile`, `IsoBuildSuperTile`, `IsoGenerateMap`, ...), but no
  handler of the script calls them, except `IsoInitEngine` (every match) and
  `IsoResetTileSet` (two debug keys). The editor's screens were not shipped (checked by
  walking every handler's calls with the `tools/iso/keymap.py` parser).
* **Ported and usable:** setting a cell's tile (`IsoSetTile`; outside the editor only in
  debug mode, so the editor writes the cell and the tile background itself), autofill,
  objects (`IsoAddObjectC`), saving the map (`IsoSaveScenarioC`) and its description
  (`sdl_save`, `IsoSaveSDCFile`). The saving has never run; `HIDDEN_AND_UNUSED.md` lists its
  known bugs.

## The files

* **Map (`.wxm`, `.wxp` for missions):** a 0x80-byte header (+0x2e tile set: 0 Desert,
  1 Arctic, 2 Molten, 3 Grass; +0x2f players; +0x38 height, +0x3a width in cells; the
  sections' places and sizes), the cells (4 bytes each, the tile in the low 15 bits), the
  object table (12 bytes an object: used, x, y, type, flags), the tile list, the AI's
  choke points. Cells are in staggered rows: cell (x, y) is drawn at (64x + 32(y & 1),
  16y); in lattice terms (u, v) = (2x + (y & 1), y), and the four neighbours of a cell are
  (u ± 1, v ± 1).
* **Objects** in the shipped maps: trees and rocks (e.g. 100-104 and 164-169 on Grass),
  the start tiles 111-118 (0x6f-0x76: the host deals them out, `startpos.c`), the energy
  wells 263 (0x107).
* **Description (`.sdc`):** a 0x18-byte header, then 0x5a-byte records. A multiplayer map
  has only the map's name (70), the player count (170) and per player the tech level (90),
  computer player (140), race (150), colour (160), men and material (180), and the energy
  wells (600: position and amounts).
* **Tile libraries (`.TL2`):** an 18-byte header (+6 the count: Grass 4,943, Desert 4,976,
  Arctic 3,981, Molten 5,179), then 0x444 bytes a tile: a blocking word (0, 1 or -1) and
  the diamond's rows of 4, 8, ..., 64, 64, ..., 4 palette indices (0: transparent). The
  `.TLH` beside it is one radar colour per tile. There is no other metadata.

## The terrain: pictures

Tiles 0-99 are flat fills and markers; the ground is a random mix of 80-88 (autofill).
From 100 on, the tiles are cut from larger **pictures** (the original editor's "super
tiles"): riverbeds, ravines, cliffs, plateau edges, made to join one another, each of
about 30-110 cells. A picture's tiles are numbered in rows: t+1 lies one cell south-east
of t, and the next row continues one cell south-west, at t+k; the rows differ in length
and start, so the pictures are not rectangles.

Nothing in the files says which tiles form a picture, but the shipped maps use almost all
tiles (Grass: 4,759 of 4,943) and always in their picture. For every tile, the tile most
often found south-east and south-west of it in the maps of its tile set gives the links
t -> t+1 and t -> t+k; these join the tiles into pictures, each tile at its place. On all
four tile sets no link contradicts another:

| Tile set | Tiles | Pictures | Their tiles |
|---|---|---|---|
| Grass | 4,943 | 99 | 4,409 |
| Desert | 4,976 | 99 | 4,445 |
| Arctic | 3,981 | 126 | 3,316 |
| Molten | 5,179 | 106 | 4,711 |

The rest are single tiles (ground, small decals) and about 100 unused tiles per set.
`tools/mapedit/pictures.py` does this and draws the pictures. The game does the same at
run time from the maps on the player's disk, so nothing derived from the game's data is
shipped. Like the original's artists, the player places pictures and chains them.

## The plan

1. Editor mode in a running map: the ticks stop (`IsoMovementLoop`), the display goes on;
   stamping a picture or a tile at the mouse.
2. The entry and the map: new map (size, tile set; ground by autofill) or open one; the
   map is started like a match with the editor flag.
3. Tools: pictures and decals, trees and rocks (objects), energy wells, start places, erase;
   a palette drawn as an overlay by the SDL layer (all shipped builds use it).
4. Saving `.wxm` + `.sdc` (the original's code, made to work), test play through SKIRMISH.

## Status

* **Done (first version):** the panel (an overlay the SDL layer lets the game logic draw over the frame, its clicks taken by an engine click hook before the interface's): PICTURES, TILES (GROUND: random ground tiles of the set), OBJECTS (energy well, start place, the set's objects with the flags the maps use most; their looks are the first frames of their sprites). The chosen item follows the mouse where a click puts it; a right click removes the object at the mouse's cell (start places then renumber). CLEAR twice: bare ground, no objects. NAME and SAVE: `<players>_<name>.wxm`, `.sdl` and `.sdc` (see the ROADMAP for how and what was fixed). Earlier:
* **Done (prototype):** Single Player has a MAP MAKER row (label from the letters of
  CAMPAIGN, BACK and CREATE: no label has a D). It walks into the lobby as SKIRMISH does,
  with the editor's mode on (`RtMapEditorMode`); a match needs two players, so the walk adds
  a computer player and presses Go, and the player picks a map and starts. In the editor's
  mode the whole tile library is loaded, nobody's start kit is placed, the ticks stop, and
  a left click places a picture, a right click picks the next one (`src/iso/editor.c`). The
  pictures are built at the first click from the maps in the game folder. The mode ends in
  the main, Single Player, connection or sessions menu.
* **Done: new maps** (2026-12-14). In the editor's mode the lobby's list starts with blank maps: New Grassland, Desert, Arctic, Volcanic (the lobby's names for the tile sets), each Small (64x128), Medium (128x256), Large (256x256) or Huge (256x512), width in cells and height in rows as in the shipped maps. They are no files until used: the lobby shows their info (`editor_new_info`), and when the host's lobby describes the chosen map (`map_send_info`) or loads its description at the start, the files are written under the entry's name: random ground of the set, two start places, and the description of the shipped 2_2Prong without its energy wells. They are deleted at the editor's first frame, and when a list is made. Found on the way: objects are placed with the map's middle at (0, 0) (x within ±32 × width, y within ±8 × height), not the cells' drawing positions; the choke points' fill stack (0x20000 bytes, from the original's path editing) overflows on a map of one large open region, so saving gives it one sized to the map; more than 128 open regions would overrun the region table (now capped); the panel's drawing read the game state after it was freed at shutdown.
* **The lobby's map list scrolls** with a click on the lower or upper end of the bar right of it (one row a click); the earlier tests missed it.
* **Next:** nothing planned (2026-12-14): the editor is done for now; undo, missions and the rest are ideas for later, below.

## Possible additions (ideas for later, noted 2026-12-14)

For multiplayer and skirmish maps, roughly in the order of use:

* **The lobby's map list** scrolled by the mouse wheel (now one click on the bar's end per row); other sizes of new maps.
* **Undo** (and redo) of the last placements, removals and CLEAR.
* **Only the playable shape:** no placing in the black area outside the map's visible hexagon.
* **Brushes:** ground and single tiles painted while the button is held, in sizes 1, 3, 5; a fill of an area with one tile kind.
* **Objects:** mirrored (flag 2) and blocking or not (flag 1) to choose, a random pick of the set's trees or rocks for a forest, an energy well's amount.
* **Checks before SAVE:** start places on reachable ground and not too close, wells near each start, a warning for a map without any.
* **Symmetry** for fair maps: placing in 2 or 4 mirrored copies at once.
* **Copy and paste** of an area; loading one's own saved map again to go on (works now through the lobby list; a direct LOAD would be quicker).
* **A minimap** of the whole map in the panel, to jump around.
* **Keys:** the tabs, the next and previous item, rotation through the pictures with the wheel.
* **Title and description** typed for the map list, not only the file name.
* **Test-play:** a match on the map from the editor, back to editing after.

Missions (`.wxp`) later: units and buildings of each side, the computer players' rules, objectives and triggers (the SDL commands the shipped missions use), briefing texts.

