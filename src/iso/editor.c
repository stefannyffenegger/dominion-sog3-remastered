/* (ours) The map editor (docs/MAPEDITOR.md): the editor mode of a running map, the
 * terrain pictures, the panel, saving.
 *
 * In the editor the game's ticks stop (IsoMovementLoop) while the display goes on, and the
 * whole tile library is loaded (not only the map's tiles). The panel at the bottom is
 * drawn over the composed frame (plat_overlay_set; its clicks come through the engine's
 * click hook): pictures, single tiles, objects (an energy well, a start place, the tile
 * set's objects), CLEAR, the name, SAVE, EXIT. The chosen item follows the mouse where a
 * left click on the map puts it; a right click removes an object. SAVE writes the map and
 * its description with the original's code, the game state set as the original's editor
 * had it (editor_save).
 *
 * The pictures (the original editor's "super tiles") are recovered at run time from how
 * the maps in the game folder use the tiles of the map's tile set: tile t+1 lies one cell
 * south-east of t, a picture's next row one cell south-west of t at t+k (1 <= k <= 40).
 * For every tile, when at least 60% of the cells south-east of it hold t+1 (south-west:
 * t+k) in the maps, the two are linked; the links join the tiles into pictures, each tile
 * at its lattice place (u, v) (cell (x, y) is lattice (2x + (y & 1), y); a step south-east
 * is (1, 1), south-west (-1, 1)). Tiles below 100 are ground and markers.
 *
 * New maps: the lobby's list starts with blank maps of each tile set and size, written as
 * files when chosen (see "new maps" below). */
#include <stdio.h> /* SEEK_SET */
#include "iso_core.h"
#include "editor.h"
#include "maptiles.h"
#include "screen.h"
#include "crt.h"
#include "platform.h"
#include "strfmt.h"
#include "imports.h"
#include "objects.h"
#include "scensave.h"
#include "sdl.h"
#include "sdcget.h"
#include "pathtable.h"
#include "aiglue.h"
#include "playerset.h"
#include "mappath.h"

#define SW_MAX 40
#define FIRST_TILE 100
#define GROUND 0xffff /* (in the single tiles: random ground) */

typedef struct {
    uint16_t tile;
    int16_t u, v; /* from the picture's first tile */
} PicCell;

typedef struct {
    int first, n;     /* into g_cells */
    int u0, v0, u1, v1; /* bounds */
} Picture;

static int g_tileset = -1, g_pic_n;
static Picture *g_pics;
static PicCell *g_cells;
static uint16_t *g_singles; /* single tiles: the ground (80-88), then the used ones of no picture */
static int g_single_n;

/* the objects of the tile set's maps (trees, rocks, ...): their types and usual flags */
#define OBJ_TYPES 0x200
#define OBJ_FLAGS 16
static uint32_t (*g_objc)[OBJ_FLAGS]; /* while scanning: per type, how often each flags value */
static uint16_t g_obj_type[OBJ_TYPES], g_obj_flags[OBJ_TYPES];
static int g_obj_n;

/* the editor's mode: MAP MAKER was chosen in the menus (the engine knows) */
int editor_active(void)
{
    return ((int(__cdecl *)(void))imp_RtMapEditorMode)();
}

/* ---- the pictures ---- */

typedef struct {
    uint32_t total_se, total_sw, next_se;
    uint32_t sw[SW_MAX + 1];
} Count;

/* counts the neighbours of the tiles in one map file of tile set `set` */
static void count_map(const char *path, int set, int ntiles, Count *c)
{
    PlatMmio f = plat_mmio_open((char *)path, 0);
    uint8_t h[0x80];
    if (!f)
        return;
    if (plat_mmio_read(f, h, 0x80) != 0x80 || h[0] != 'W' || h[1] != 'X' || h[0x2e] != set) {
        plat_mmio_close(f);
        return;
    }
    int w = P(uint16_t, h, 0x3a), ht = P(uint16_t, h, 0x38);
    uint32_t *cells = w > 0 && ht > 0 ? winmalloc((SIZE_T)w * ht * 4, 1) : NULL;
    if (cells && plat_mmio_seek(f, P(int32_t, h, 0x42), SEEK_SET) >= 0 &&
        plat_mmio_read(f, cells, w * ht * 4) == w * ht * 4) {
        for (int y = 0; y + 1 < ht; y++)
            for (int x = 0; x < w; x++) {
                int t = (int)(cells[y * w + x] & 0x7fff), xs = x + (y & 1), xw = xs - 1;
                if (t < FIRST_TILE || t >= ntiles)
                    continue;
                if (xs < w) {
                    c[t].total_se++;
                    c[t].next_se += (int)(cells[(y + 1) * w + xs] & 0x7fff) == t + 1;
                }
                if (xw >= 0) {
                    int k = (int)(cells[(y + 1) * w + xw] & 0x7fff) - t;
                    c[t].total_sw++;
                    if (k >= 1 && k <= SW_MAX)
                        c[t].sw[k]++;
                }
            }
    }
    if (cells)
        winfree(cells);
    /* the objects: 12 bytes each (used, x, y, type, flags) */
    uint32_t size = P(uint32_t, h, 0x4c);
    uint8_t *objs = g_objc && size && size < 0x10000 ? winmalloc(size, 0) : NULL;
    if (objs && plat_mmio_seek(f, P(int32_t, h, 0x50), SEEK_SET) >= 0 && plat_mmio_read(f, objs, (LONG)size) == (LONG)size)
        for (uint32_t i = 0; i + 12 <= size; i += 12) {
            uint16_t type = P(uint16_t, objs, i + 8), flags = P(uint16_t, objs, i + 10);
            if (P(int32_t, objs, i) > 0 && type < OBJ_TYPES && flags < OBJ_FLAGS)
                g_objc[type][flags]++;
        }
    if (objs)
        winfree(objs);
    plat_mmio_close(f);
}

/* the object types offered: those of the maps, but the start places (0x6f-0x7b, made by
 * the editor's own tool), the mission's (0xb4-0x103), the wells (0x104-0x107, their own
 * tool) and 0x118 (a part of another) */
static void objects_choose(void)
{
    g_obj_n = 0;
    for (int t = 0; t < OBJ_TYPES; t++) {
        if ((t >= 0x6f && t <= 0x7b) || (t >= 0xb4 && t <= 0x107) || t == 0x118)
            continue;
        int best = -1;
        for (int f = 0; f < OBJ_FLAGS; f++)
            if (g_objc[t][f] && (best < 0 || g_objc[t][f] > g_objc[t][best]))
                best = f;
        if (best >= 0)
            g_obj_type[g_obj_n] = (uint16_t)t, g_obj_flags[g_obj_n++] = (uint16_t)best;
    }
}

static void pictures_free(void)
{
    if (g_pics)
        winfree(g_pics);
    if (g_cells)
        winfree(g_cells);
    if (g_singles)
        winfree(g_singles);
    g_pics = NULL, g_cells = NULL, g_singles = NULL, g_pic_n = 0, g_single_n = 0, g_obj_n = 0, g_tileset = -1;
}

/* the pictures of tile set `set` (ntiles tiles), from the maps in folder `dir` */
static void pictures_build(const char *dir, int set, int ntiles)
{
    char path[300];
    PlatFindData fd;
    pictures_free();
    Count *c = winmalloc((SIZE_T)ntiles * sizeof *c, 1);
    int *down = winmalloc((SIZE_T)ntiles * sizeof *down, 1), *seen = winmalloc((SIZE_T)ntiles * sizeof *seen, 1);
    int16_t *pu = winmalloc((SIZE_T)ntiles * 2, 1), *pv = winmalloc((SIZE_T)ntiles * 2, 1);
    int *stack = winmalloc((SIZE_T)ntiles * sizeof *stack, 1);
    g_pics = winmalloc((SIZE_T)ntiles * sizeof *g_pics, 1);
    g_cells = winmalloc((SIZE_T)ntiles * sizeof *g_cells, 1);
    g_objc = winmalloc(OBJ_TYPES * sizeof *g_objc, 1);
    if (!g_objc ||
        !c || !down || !seen || !pu || !pv || !stack || !g_pics || !g_cells)
        goto done;
    for (const char *const *ext = (const char *const[]){"*.wxm", "*.wxp", NULL}; *ext; ext++) {
        str_printf(path, "%s%s", dir, *ext);
        PlatFind ff = plat_find_first(path, &fd);
        if (!ff)
            continue;
        do {
            str_printf(path, "%s%s", dir, fd.name);
            count_map(path, set, ntiles, c);
        } while (plat_find_next(ff, &fd));
        plat_find_close(ff);
    }
    /* the links: right[t] (t -> t+1), down[t] = k (t -> t+k) */
    for (int t = FIRST_TILE; t < ntiles; t++) {
        down[t] = 0;
        if (!c[t].total_sw)
            continue;
        for (int k = 1; k <= SW_MAX; k++)
            if (c[t].sw[k] * 5 >= c[t].total_sw * 3)
                down[t] = k;
    }
#define RIGHT(t) ((t) + 1 < ntiles && c[t].total_se && c[t].next_se * 5 >= c[t].total_se * 3)
    for (int t = FIRST_TILE; t < ntiles; t++) {
        if (seen[t])
            continue;
        int first = g_pic_n ? g_pics[g_pic_n - 1].first + g_pics[g_pic_n - 1].n : 0, n = 0, sp = 0;
        seen[t] = 1, pu[t] = 0, pv[t] = 0, stack[sp++] = t;
        while (sp) {
            int a = stack[--sp];
            g_cells[first + n++] = (PicCell){(uint16_t)a, pu[a], pv[a]};
            /* the four links of a: right, left, down, up */
            int nb[4] = {RIGHT(a) ? a + 1 : -1, a > FIRST_TILE && RIGHT(a - 1) ? a - 1 : -1, down[a] ? a + down[a] : -1, -1};
            int du[4] = {1, -1, -1, 1}, dv[4] = {1, -1, 1, -1};
            for (int k = 1; k <= SW_MAX && a - k >= FIRST_TILE; k++)
                if (down[a - k] == k) {
                    nb[3] = a - k;
                    break;
                }
            for (int i = 0; i < 4; i++) {
                int b = nb[i];
                if (b < FIRST_TILE || b >= ntiles || seen[b])
                    continue;
                seen[b] = 1, pu[b] = (int16_t)(pu[a] + du[i]), pv[b] = (int16_t)(pv[a] + dv[i]);
                stack[sp++] = b;
            }
        }
        if (n < 2)
            continue; /* (a single tile) */
        for (int i = first; i < first + n; i++)
            seen[g_cells[i].tile] = 2;
        Picture *p = &g_pics[g_pic_n++];
        *p = (Picture){first, n, 0x7fff, 0x7fff, -0x7fff, -0x7fff};
        for (int i = first; i < first + n; i++) {
            PicCell *q = &g_cells[i];
            p->u0 = q->u < p->u0 ? q->u : p->u0, p->u1 = q->u > p->u1 ? q->u : p->u1;
            p->v0 = q->v < p->v0 ? q->v : p->v0, p->v1 = q->v > p->v1 ? q->v : p->v1;
        }
    }
#undef RIGHT
    g_singles = winmalloc((SIZE_T)ntiles * 2, 1);
    if (!g_singles)
        goto done;
    g_singles[g_single_n++] = GROUND; /* (the ground: random tiles 80-88) */
    for (int t = FIRST_TILE; t < ntiles; t++) {
        if (seen[t] == 1 && (c[t].total_se || c[t].total_sw))
            g_singles[g_single_n++] = (uint16_t)t;
    }
    objects_choose();
    g_tileset = set;
done:
    if (c)
        winfree(c);
    if (down)
        winfree(down);
    if (seen)
        winfree(seen);
    if (pu)
        winfree(pu);
    if (pv)
        winfree(pv);
    if (stack)
        winfree(stack);
    if (g_objc)
        winfree(g_objc);
    g_objc = NULL;
    if (g_tileset < 0)
        pictures_free();
}

static void pictures_ready(void)
{
    int set = I(uint16_t, 0xc340);
    if (g_tileset == set)
        return;
    pictures_build((const char *)(g_iso + 0xc1e1), set, I(int32_t, 0xcda2));
    char msg[80];
    str_printf(msg, "editor: %d pictures for tile set %d\n", g_pic_n, set);
    plat_debug_print(msg);
}

/* ---- placing ---- */

static int on_map(int x, int y) { return x >= 0 && y >= 0 && x < I(int32_t, ISO_MAP_W) && y < I(int32_t, ISO_MAP_H); }

/* cell (x, y) gets tile `tile`, also in the tile background */
static void set_tile(int x, int y, int tile)
{
    if (x < 0 || y < 0 || x >= I(int32_t, ISO_MAP_W) || y >= I(int32_t, ISO_MAP_H))
        return;
    int c = (y << (I(uint8_t, ISO_MAP_SHIFT) & 0x1f)) + x;
    IP(uint32_t *, ISO_MAP)[c] = (IP(uint32_t *, ISO_MAP)[c] & 0xffff8000) | (uint32_t)(tile & 0x7fff);
    PP(int16_t *, IP(uint8_t *, 0x1960), 8)[c] = (int16_t)tile;
}

/* picture `k` centred on cell (x, y) */
static void place_picture(int k, int x, int y)
{
    Picture *p = &g_pics[k];
    int u = 2 * x + (y & 1), v = y;
    int cu = (p->u0 + p->u1) / 2, cv = (p->v0 + p->v1) / 2;
    if ((cu - cv) & 1) /* (the offsets keep u - v even) */
        cu++;
    for (int i = p->first; i < p->first + p->n; i++) {
        PicCell *q = &g_cells[i];
        int tu = u + q->u - cu, tv = v + q->v - cv;
        if (tv < 0 || ((tu - (tv & 1)) & 1))
            continue;
        set_tile((tu - (tv & 1)) / 2, tv, q->tile);
    }
    IsoRescanMap(g_iso);
    IsoRefreshScreen(g_iso);
}

/* the ground of the tile set: its tiles (Desert 50-59, Arctic 60-69, Molten 70-75,
 * Grass 80-88), a random one */
static const int ground_first[4] = {50, 60, 70, 80}, ground_n[4] = {10, 10, 6, 9};
static int ground_tile(void)
{
    int set = I(uint16_t, 0xc340) & 3;
    return ground_first[set] + (int)(crt_rand() % (uint32_t)ground_n[set]);
}
static int ground_shown(void) { return ground_first[I(uint16_t, 0xc340) & 3] + 4; }

/* ---- the panel ---- */

enum { TAB_PICTURES, TAB_TILES, TAB_OBJECTS, TABS };
static const char *const tab_names[TABS] = {"PICTURES", "TILES", "OBJECTS"};
/* the objects tab: an energy well, a start place, then the map objects */
enum { ITEM_WELL, ITEM_START, ITEM_OBJECTS };
#define START_FIRST 0x6f
#define STARTS 8
#define WELL_AMOUNT 30000 /* (the shipped maps' wells: 30000 of 30000, every 200 ticks) */
#define WELL_INTERVAL 200
static int g_tab, g_pick[TABS], g_first[TABS]; /* the chosen item, the first shown */
static uint32_t g_frame_at;                     /* the last editor frame (iso_time_ms) */
static int g_hooked;
static int32_t g_ox, g_oy, g_sw, g_sh; /* the screen: the engine's origin on it, its size */
static char g_name[24] = "MyMap";     /* the map's name: saved as <players>_<name>.wxm */
static int g_name_focus;              /* typing into the name */
static char g_msg[96];                /* a message on the status line, for a while */
static uint32_t g_msg_at;
static char g_saved[40];              /* the file saved last (replaced without asking) */
static char g_replace[40];            /* a file asked to be replaced: SAVE again does */

/* the tab row: the tabs, then CLEAR, the name, SAVE and EXIT */
#define TAB_STEP 80
#define CLEAR_X(pr) ((pr)[2] - 392)
#define CLEAR_W 56
#define NAME_X(pr) ((pr)[2] - 332)
#define NAME_W 186
#define SAVE_X(pr) ((pr)[2] - 140)
#define SAVE_W 64
#define EXIT_X(pr) ((pr)[2] - 70)
#define EXIT_W 64
static uint32_t g_clear_at, g_exit_at; /* CLEAR, EXIT asked: again within a few seconds does it */

#define BOX_W 88 /* a preview's box */
#define TAB_H 14
#define STATUS_H 12

/* the tile library's file, read whole for the previews */
static uint8_t *g_lib;
static int g_lib_set = -1, g_lib_n;

static void lib_ready(void)
{
    int set = I(uint16_t, 0xc340);
    if (g_lib_set == set)
        return;
    if (g_lib)
        winfree(g_lib);
    g_lib = NULL, g_lib_n = 0, g_lib_set = set;
    PlatMmio f = plat_mmio_open((char *)(g_iso + set * 0x104 + 0xc352), 0);
    if (!f)
        return;
    int32_t size = plat_mmio_seek(f, 0, SEEK_END);
    if (size > 0x12 && (g_lib = winmalloc((SIZE_T)size, 0)) != NULL) {
        plat_mmio_seek(f, 0, SEEK_SET);
        if (plat_mmio_read(f, g_lib, size) != size) {
            winfree(g_lib);
            g_lib = NULL;
        } else {
            g_lib_n = P(int32_t, g_lib, 6);
            if (0x12 + (int64_t)g_lib_n * 0x444 > size)
                g_lib_n = (size - 0x12) / 0x444;
        }
    }
    plat_mmio_close(f);
}

/* an object's look: the first frame of its sprite, as palette indices; kind 3 a pixel,
 * 1 shadow, 0 none. (ox, oy): the frame's top left from the object's place */
typedef struct {
    int w, h, ox, oy;
    uint8_t *pix, *kind;
} Thumb;
static Thumb g_thumbs[ITEM_OBJECTS + OBJ_TYPES];
static int g_thumbs_set = -1;

static void thumbs_free(void)
{
    for (int i = 0; i < ITEM_OBJECTS + OBJ_TYPES; i++) {
        if (g_thumbs[i].pix)
            winfree(g_thumbs[i].pix);
        g_thumbs[i] = (Thumb){0};
    }
    g_thumbs_set = -1;
}

/* the look of object type `type`: a copy of its sprite (as IsoAddObjectC makes it), its
 * first frame decoded, the copy dropped */
static void thumb_make(Thumb *th, int type)
{
    void *app = IP(void *, ISO_APP);
    uint8_t *table = IP(uint8_t *, 0x1930);
    if (!table)
        return;
    int32_t res = P(int32_t, PP(uint8_t *, table, 0), P(int32_t, table, 0x2c) * type * 4);
    if (res < 1)
        return;
    uint32_t obj = RtCopy(app, (unsigned)res);
    RtLoad(app, obj);
    uint8_t *spr = PTR32_AT(uint8_t *, RtGetResource(app, obj), 1);
    uint8_t *dib = spr && RtGetResType(app, obj) == 0x14 && PP(void *, spr, 0x24) && PP(uint32_t *, spr, 0x24)[0] >> 16 /* (a bitmap, not a resource id) */
                       ? PPA(uint8_t *, spr, 0x24, 0)
                       : NULL;
    int w = dib ? P(int32_t, dib, 4) : 0, h = dib ? P(int32_t, dib, 0xc) : 0;
    const uint8_t *bits = dib ? PP(const uint8_t *, dib, 0x20) : NULL;
    if (bits && w > 0 && h > 0 && w <= 1024 && h <= 1024 && (th->pix = winmalloc((SIZE_T)w * h * 2, 1)) != NULL) {
        th->kind = th->pix + w * h;
        th->w = w, th->h = h;
        th->ox = -(w - 1) / 2 + P(int32_t, dib, 0x14), th->oy = -(h - 1) / 2 + P(int32_t, dib, 0x18);
        if (P(uint32_t, dib, 0x10) & 0x80) { /* coded rows, bottom first */
            const uint8_t *q = bits;
            for (int r = 0; r < h; r++) {
                int y = h - 1 - r, x = 0, n = q[0];
                q += 2;
                for (int k = 0; k < n && x < w; k++) {
                    int v = q[0] | q[1] << 8, len = v & 0x7ff, t = v >> 11;
                    q += 2;
                    for (int i = 0; i < len && x + i < w; i++) {
                        th->kind[y * w + x + i] = (uint8_t)(t == 3 ? 3 : t == 1 ? 1 : 0);
                        th->pix[y * w + x + i] = t == 3 ? q[i] : 0;
                    }
                    if (t == 3)
                        q += len + (len & 1);
                    x += len;
                }
            }
        } else { /* plain rows, bottom first, colour 0 clear */
            int pitch = P(int32_t, dib, 8);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++) {
                    uint8_t v = bits[(h - 1 - y) * pitch + x];
                    th->pix[y * w + x] = v, th->kind[y * w + x] = v ? 3 : 0;
                }
        }
    }
    RtDelete(app, obj);
}

/* the objects' looks for the tile set (in the game's own time: from editor_frame) */
static void thumbs_ready(void)
{
    int set = I(uint16_t, 0xc340);
    if (g_thumbs_set == set || g_tileset != set)
        return;
    thumbs_free();
    g_thumbs_set = set;
    thumb_make(&g_thumbs[ITEM_WELL], 0x104 + set);
    thumb_make(&g_thumbs[ITEM_START], START_FIRST);
    for (int i = 0; i < g_obj_n; i++)
        thumb_make(&g_thumbs[ITEM_OBJECTS + i], g_obj_type[i]);
}

typedef struct {
    uint32_t *px;
    int w, h, stride;
} Canvas;

static void blend(uint32_t *d, uint32_t c, int alpha) /* alpha 0-256 */
{
    if (alpha >= 256) {
        *d = c;
        return;
    }
    uint32_t o = *d, rb = ((o & 0xff00ff) * (uint32_t)(256 - alpha) + (c & 0xff00ff) * (uint32_t)alpha) >> 8;
    uint32_t g = ((o & 0xff00) * (uint32_t)(256 - alpha) + (c & 0xff00) * (uint32_t)alpha) >> 8;
    *d = (rb & 0xff00ff) | (g & 0xff00);
}

static void fill(Canvas *cv, int x0, int y0, int x1, int y1, uint32_t c, int alpha)
{
    x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0, x1 = x1 > cv->w ? cv->w : x1, y1 = y1 > cv->h ? cv->h : y1;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            blend(&cv->px[y * cv->stride + x], c, alpha);
}

static void frame_rect(Canvas *cv, int x0, int y0, int x1, int y1, uint32_t c)
{
    fill(cv, x0, y0, x1, y0 + 1, c, 256);
    fill(cv, x0, y1 - 1, x1, y1, c, 256);
    fill(cv, x0, y0, x0 + 1, y1, c, 256);
    fill(cv, x1 - 1, y0, x1, y1, c, 256);
}

/* tile `t` with its corner at (x, y), 1:1, or every `step`-th pixel at 1/step size */
static void draw_tile(Canvas *cv, const uint32_t *pal, int t, int x, int y, int alpha, int step, const int clip[4])
{
    if (!g_lib || t < 0 || t >= g_lib_n || !pal)
        return;
    const uint8_t *r = g_lib + 0x12 + t * 0x444 + 4;
    for (int row = 0; row < 32; row++) {
        int n = row < 16 ? 4 * (row + 1) : 4 * (32 - row);
        if (row % step == 0) {
            int dy = y + row / step;
            if (dy >= clip[1] && dy < clip[3])
                for (int i = 0; i < n; i += 1) {
                    int sx = 32 - n / 2 + i;
                    if (sx % step || !r[i])
                        continue;
                    int dx = x + sx / step;
                    if (dx >= clip[0] && dx < clip[2])
                        blend(&cv->px[dy * cv->stride + dx], pal[r[i]], alpha);
                }
        }
        r += n;
    }
}

/* picture `k` with its top left at (x, y), 1/step size */
static void draw_picture(Canvas *cv, const uint32_t *pal, int k, int x, int y, int alpha, int step, const int clip[4])
{
    Picture *p = &g_pics[k];
    for (int i = p->first; i < p->first + p->n; i++) {
        PicCell *q = &g_cells[i];
        draw_tile(cv, pal, q->tile, x + (q->u - p->u0) * 32 / step, y + (q->v - p->v0) * 16 / step, alpha, step, clip);
    }
}

/* an object's look with its place at (x, y), 1/step size */
static void draw_thumb(Canvas *cv, const uint32_t *pal, const Thumb *th, int x, int y, int alpha, int step,
                       const int clip[4])
{
    if (!th->pix || !pal)
        return;
    for (int ty = 0; ty < th->h; ty += step) {
        int dy = y + th->oy / step + ty / step;
        if (dy < clip[1] || dy >= clip[3])
            continue;
        for (int tx = 0; tx < th->w; tx += step) {
            int dx = x + th->ox / step + tx / step, k = th->kind[ty * th->w + tx];
            if (!k || dx < clip[0] || dx >= clip[2])
                continue;
            uint32_t *d = &cv->px[dy * cv->stride + dx];
            if (k == 3)
                blend(d, pal[th->pix[ty * th->w + tx]], alpha);
            else
                blend(d, 0, alpha / 3);
        }
    }
}

static int item_count(int tab)
{
    return tab == TAB_PICTURES ? g_pic_n : tab == TAB_TILES ? g_single_n : ITEM_OBJECTS + g_obj_n;
}

static const char *const item_names[ITEM_OBJECTS] = {"WELL", "START"};

/* the panel, on the screen: below the map's part (the engine's coordinates have their
 * origin at (g_ox, g_oy) on the screen) */
static void panel_rect(int r[4])
{
    int top = I(int32_t, 0xd787 + 12) + g_oy;
    if (top <= 40 || top > g_sh - 40)
        top = g_sh - 110;
    r[0] = 0, r[1] = top, r[2] = g_sw, r[3] = g_sh;
}

static int boxes_shown(const int pr[4]) { return (pr[2] - pr[0] - 40) / (BOX_W + 4); }

static void draw_panel(Canvas *cv, const uint32_t *pal)
{
    int pr[4];
    char text[96];
    panel_rect(pr);
    fill(cv, pr[0], pr[1], pr[2], pr[3], 0x101418, 232);
    fill(cv, pr[0], pr[1], pr[2], pr[1] + 1, 0x8a6a30, 256);
    /* the tabs */
    for (int t = 0; t < TABS; t++) {
        int x = 6 + t * TAB_STEP;
        if (t == g_tab)
            fill(cv, x - 2, pr[1] + 2, x + TAB_STEP - 6, pr[1] + TAB_H, 0x8a6a30, 256);
        plat_overlay_text(x + 2, pr[1] + 4, t == g_tab ? 0x000000 : 0xd8c088, tab_names[t]);
    }
    /* the name and SAVE */
    fill(cv, NAME_X(pr), pr[1] + 2, NAME_X(pr) + NAME_W, pr[1] + TAB_H, g_name_focus ? 0x303830 : 0x202420, 256);
    frame_rect(cv, NAME_X(pr), pr[1] + 2, NAME_X(pr) + NAME_W, pr[1] + TAB_H, g_name_focus ? 0xffd040 : 0x505050);
    str_printf(text, "NAME %s%s", g_name, g_name_focus && (iso_time_ms() / 400) & 1 ? "_" : "");
    plat_overlay_text(NAME_X(pr) + 4, pr[1] + 4, 0xd8c088, text);
    fill(cv, CLEAR_X(pr), pr[1] + 2, CLEAR_X(pr) + CLEAR_W, pr[1] + TAB_H, 0x5a4020, 256);
    plat_overlay_text(CLEAR_X(pr) + (CLEAR_W - 40) / 2, pr[1] + 4, 0xd8c088, "CLEAR");
    fill(cv, SAVE_X(pr), pr[1] + 2, SAVE_X(pr) + SAVE_W, pr[1] + TAB_H, 0x8a6a30, 256);
    plat_overlay_text(SAVE_X(pr) + (SAVE_W - 32) / 2, pr[1] + 4, 0x000000, "SAVE");
    fill(cv, EXIT_X(pr), pr[1] + 2, EXIT_X(pr) + EXIT_W, pr[1] + TAB_H, 0x5a4020, 256);
    plat_overlay_text(EXIT_X(pr) + (EXIT_W - 32) / 2, pr[1] + 4, 0xd8c088, "EXIT");
    /* the previews, with arrows to page */
    int n = item_count(g_tab), shown = boxes_shown(pr), y0 = pr[1] + TAB_H + 4, y1 = pr[3] - STATUS_H - 4;
    if (g_first[g_tab] > n - shown)
        g_first[g_tab] = n - shown;
    if (g_first[g_tab] < 0)
        g_first[g_tab] = 0;
    plat_overlay_text(6, (y0 + y1) / 2 - 4, g_first[g_tab] > 0 ? 0xffffff : 0x505050, "<");
    plat_overlay_text(pr[2] - 14, (y0 + y1) / 2 - 4, g_first[g_tab] + shown < n ? 0xffffff : 0x505050, ">");
    for (int b = 0; b < shown && g_first[g_tab] + b < n; b++) {
        int k = g_first[g_tab] + b, x0 = 20 + b * (BOX_W + 4), clip[4] = {x0 + 1, y0 + 1, x0 + BOX_W - 1, y1 - 1};
        fill(cv, x0, y0, x0 + BOX_W, y1, 0x000000, 160);
        if (g_tab == TAB_PICTURES) {
            Picture *p = &g_pics[k];
            int pw = (p->u1 - p->u0) * 32 + 64, ph = (p->v1 - p->v0) * 16 + 32, step = 1;
            while (pw / step > BOX_W - 4 || ph / step > y1 - y0 - 4)
                step++;
            draw_picture(cv, pal, k, x0 + (BOX_W - pw / step) / 2, y0 + (y1 - y0 - ph / step) / 2, 256, step, clip);
        } else if (g_tab == TAB_OBJECTS) {
            const Thumb *th = &g_thumbs[k];
            int step = 1;
            while (th->w / step > BOX_W - 4 || th->h / step > y1 - y0 - 4)
                step++;
            /* (its place is where its frame's middle comes in the box) */
            draw_thumb(cv, pal, th, x0 + BOX_W / 2 - (th->ox + th->w / 2) / step,
                       (y0 + y1) / 2 - (th->oy + th->h / 2) / step, 256, step, clip);
            if (k < ITEM_OBJECTS)
                plat_overlay_text(x0 + 4, y0 + 4, 0xffffff, item_names[k]);
        } else {
            int t = g_singles[k] == GROUND ? ground_shown() : g_singles[k];
            draw_tile(cv, pal, t, x0 + (BOX_W - 64) / 2, y0 + (y1 - y0 - 32) / 2, 256, 1, clip);
            if (g_singles[k] == GROUND)
                plat_overlay_text(x0 + 4, y0 + 4, 0xffffff, "GROUND");
        }
        frame_rect(cv, x0, y0, x0 + BOX_W, y1, k == g_pick[g_tab] ? 0xffd040 : 0x505050);
    }
    /* the status line */
    if (g_tab == TAB_PICTURES)
        str_printf(text, "Picture %d of %d.  Left click: place.  Right click: remove an object.", g_pick[g_tab] + 1, n);
    else if (g_tab == TAB_TILES)
        str_printf(text, "Tile %d of %d.  Left click: place.  Right click: remove an object.", g_pick[g_tab] + 1, n);
    else
        str_printf(text, "Object %d of %d.  Left click: place.  Right click: remove one.", g_pick[g_tab] + 1, n);
    if (g_msg[0] && iso_time_ms() - g_msg_at < 6000)
        plat_overlay_text(6, pr[3] - STATUS_H, 0xffd040, g_msg);
    else
        plat_overlay_text(6, pr[3] - STATUS_H, 0xa0a0a0, text);
}

/* the chosen picture (or tile) under the mouse, see-through, where a click would put it */
static void draw_ghost(Canvas *cv, const uint32_t *pal)
{
    int mx = I(int32_t, 0xd76d), my = I(int32_t, 0xd771), pr[4];
    panel_rect(pr);
    if (my + g_oy >= pr[1] || !item_count(g_tab))
        return;
    int x = mx + I(int32_t, 0xcd82), y = my + I(int32_t, 0xcd86), sx, sy;
    IsoVTilePos(g_iso, &x, &y, &sx, &sy);
    if (!on_map(x, y))
        return;
    /* (sx, sy: the cell's corner less 0xd709/0xd71e; the mouse's point went in less the
     * scroll and plus those) */
    sx += -I(int32_t, 0xcd82) + g_ox, sy += -I(int32_t, 0xcd86) + g_oy;
    int clip[4] = {0, 0, cv->w, pr[1]};
    if (g_tab == TAB_OBJECTS) { /* (an object's place: the cell's middle) */
        draw_thumb(cv, pal, &g_thumbs[g_pick[g_tab]], sx + 0x20, sy + 0x10, 170, 1, clip);
        return;
    }
    if (g_tab == TAB_TILES) {
        draw_tile(cv, pal, g_singles[g_pick[g_tab]] == GROUND ? ground_shown() : g_singles[g_pick[g_tab]], sx, sy, 150, 1, clip);
        return;
    }
    Picture *p = &g_pics[g_pick[g_tab]];
    int cu = (p->u0 + p->u1) / 2, cv_ = (p->v0 + p->v1) / 2;
    if ((cu - cv_) & 1)
        cu++;
    /* the mouse's cell is where the picture's (cu, cv) goes; its corner is (sx, sy) */
    draw_picture(cv, pal, g_pick[g_tab], sx + (p->u0 - cu) * 32, sy + (p->v0 - cv_) * 16, 150, 1, clip);
}

/* the objects' table (iso+0x192c: 0x800 slots of 0x12 bytes: +0 used, +4/+6 the place,
 * +8 the type, +0xa the flags) */
#define OBJ(k) (IP(uint8_t *, 0x192c) + (k) * 0x12)
#define OBJ_SLOTS 0x800

/* the start places, numbered in the table's order (the host deals out the first ones of
 * the table): their cells marked with their number (they are not shown in the game) */
static void draw_starts(Canvas *cv)
{
    int pr[4], n = 0;
    char num[4];
    panel_rect(pr);
    if (!IP(uint8_t *, 0x192c))
        return;
    for (int k = 0; k < OBJ_SLOTS; k++) {
        uint16_t type = P(uint16_t, OBJ(k), 8);
        if (P(int32_t, OBJ(k), 0) <= 0 || type < START_FIRST || type >= START_FIRST + STARTS)
            continue;
        int x = P(int16_t, OBJ(k), 4) - I(int32_t, 0xcd82) + g_ox, y = P(int16_t, OBJ(k), 6) - I(int32_t, 0xcd86) + g_oy;
        n++;
        if (y - 16 < 0 || y + 16 > pr[1] || x < 32 || x > cv->w - 32)
            continue;
        for (int r = -15; r <= 15; r++) { /* the cell's diamond */
            int half = 2 * (16 - (r < 0 ? -r : r));
            fill(cv, x - half, y + r, x + half, y + r + 1, 0x2060ff, 110);
        }
        str_printf(num, "%d", n);
        plat_overlay_text(x - 4, y - 4, 0xffffff, num);
    }
}

/* the overlay: while the editor's map is up (no frame for a while, as in the game's menu
 * or after the match: gone) */
static void editor_draw(uint32_t *frame, uint32_t w, uint32_t h, int32_t ox, int32_t oy, const uint32_t *pal)
{
    if (!editor_active() || !g_iso || !IP(void *, ISO_MAP) || iso_time_ms() - g_frame_at > 500) {
        plat_overlay_set(NULL);
        return;
    }
    g_ox = ox, g_oy = oy, g_sw = (int32_t)w, g_sh = (int32_t)h;
    Canvas cv = {frame, (int)w, (int)h, (int)w};
    pictures_ready();
    lib_ready();
    draw_starts(&cv);
    draw_ghost(&cv, pal);
    draw_panel(&cv, pal);
}

static int starts_count(void);

static void message(const char *text)
{
    str_copy(g_msg, text);
    g_msg_at = iso_time_ms();
}

/* rule set 0 of the shipped multiplayer maps (nearly all have it): two rules, and the
 * objectives won and lost */
static const char standard_rules[] = "  DEFRULE\n"
                                     "    DEFSLOT = 31\n"
                                     "    DEFSLOT = 8\n"
                                     "  DEFRULE_END\n"
                                     "  DEFRULE\n"
                                     "    DEFSLOT = 30\n"
                                     "    DEFSLOT = 9, 3\n"
                                     "  DEFRULE_END\n"
                                     "\n"
                                     "OBJECTIVE = 0, 0\n"
                                     "  GAME_WON\n"
                                     "OBJECTIVE = 1, 0\n"
                                     "  GAME_LOST\n";

/* the game state the description is written from, as the original's editor had it: the
 * players' men and material (1000 and 10000 of each kind), tech level 13, colours 0, the
 * AI's temporary files (rule set 0 the shipped maps' one); `back` puts it all back and
 * removes the files */
static void description_state(int back)
{
    static uint8_t keep[0xc8];
    static int32_t colour[8];
    if (!back) {
        memcpy(keep, g_iso + 0xd9e6, sizeof keep);
        for (int p = 0; p < 8; p++)
            colour[p] = I(int32_t, p * ISO_PLAYER_SIZE + 0x1ba2), I(int32_t, p * ISO_PLAYER_SIZE + 0x1ba2) = 0;
        IsoInitMapEditAITempFiles();
        void *f = crt_fopen("_AITemp0.txt", "w");
        if (f) {
            crt_fputs(standard_rules, f);
            crt_fclose(f);
        }
        return;
    }
    memcpy(g_iso + 0xd9e6, keep, sizeof keep);
    for (int p = 0; p < 8; p++)
        I(int32_t, p * ISO_PLAYER_SIZE + 0x1ba2) = colour[p];
    for (int k = 0; k < 9; k++) {
        char name[16];
        str_printf(name, "_AITemp%d.txt", k);
        plat_file_delete(name);
    }
}

/* saves the map as <players>_<name>.wxm in the game's folder, with its description
 * (<players>_<name>.sdl, written by the original's code, and compiled as the original did
 * to the .sdc the map lists read). The players: the start places. */
static void editor_save(void)
{
    char file[40], sdl[40], sdc[40], dir[sizeof g_saved + 260];
    int players = starts_count();
    if (players < 2) {
        message("Place at least 2 start places first (OBJECTS: START).");
        return;
    }
    if (!g_name[0]) {
        message("Give the map a name first.");
        return;
    }
    str_printf(file, "%d_%s.wxm", players, g_name);
    PlatMmio f = plat_mmio_open(file, 0);
    if (f) {
        plat_mmio_close(f);
        if (crt_strcmpi(file, g_saved) && crt_strcmpi(file, g_replace)) {
            str_copy(g_replace, file);
            str_printf(g_msg, "%s exists. SAVE again to replace it.", file);
            g_msg_at = iso_time_ms();
            return;
        }
    }
    g_replace[0] = 0;
    int32_t races[8] = {0};
    /* (as the original's editor saved, outside a game: the AI's choke points are made, no
     * terrain analysis is written, as in the shipped maps) */
    int32_t in_game = I(int32_t, 0x154);
    I(int32_t, 0x154) = 0;
    /* (the cells' top byte: which players have seen them; not saved) */
    uint32_t ncells = (uint32_t)I(int32_t, ISO_MAP_H) << (I(uint8_t, ISO_MAP_SHIFT) & 0x1f);
    /* (the choke points' fill stack: the original's path editing made it, 0x20000 bytes,
     * enough where choke points cut the map into small regions; a cell is pushed at most
     * four times, so here one big enough for a map that is one open region) */
    void *old_stack = GP(void *, 0x10152f6c), *stack = winmalloc(ncells * 5 * 8 + 0x100, 0);
    GP_SET(void *, 0x10152f6c, stack);
    uint8_t *seen = winmalloc(ncells, 0);
    if (seen)
        for (uint32_t i = 0; i < ncells; i++) {
            seen[i] = (uint8_t)(IP(uint32_t *, ISO_MAP)[i] >> 24);
            IP(uint32_t *, ISO_MAP)[i] &= 0xffffff;
        }
    description_state(0);
    int32_t err = seen && stack ? scenario_save(file, g_name, players, races, 1) : -1;
    description_state(1);
    if (seen) {
        for (uint32_t i = 0; i < ncells; i++)
            IP(uint32_t *, ISO_MAP)[i] |= (uint32_t)seen[i] << 24;
        winfree(seen);
    }
    if (stack && GP(void *, 0x10152f6c) == stack) /* (a failed save freed it: path_table_free) */
        winfree(stack);
    GP_SET(void *, 0x10152f6c, old_stack);
    I(int32_t, 0x154) = in_game;
    int ok = !err;
    if (ok) { /* (the description: compiled, not carried out, as outside a network game) */
        str_copy(sdl, file), str_copy(sdc, file);
        str_copy(sdl + crt_strlen(sdl) - 3, "sdl"), str_copy(sdc + crt_strlen(sdc) - 3, "sdc");
        str_copy(dir, (const char *)(g_iso + 0xc1e1));
        int32_t net = I(int32_t, 0x175);
        I(int32_t, 0x175) = 0;
        ok = sdl_load(sdl, dir, 0) && sdc_save(sdc, 0) == 1;
        I(int32_t, 0x175) = net;
    }
    if (ok) {
        str_copy(g_saved, file);
        str_printf(g_msg, "Saved as %s (%d players).", file, players);
    } else {
        str_printf(g_msg, "Could not save %s (%d).", file, (int)err);
    }
    g_msg_at = iso_time_ms();
}

/* CLEAR, twice: the whole map bare ground, every object gone (a new map of this one's size
 * and tile set) */
static void editor_clear(void)
{
    if (iso_time_ms() - g_clear_at > 4000) {
        g_clear_at = iso_time_ms();
        message("CLEAR again to make the whole map bare ground, without objects.");
        return;
    }
    g_clear_at = 0;
    for (int k = 0; k < OBJ_SLOTS; k++)
        if (P(int32_t, OBJ(k), 0) > 0)
            IsoDeleteObjectC(g_iso, (uint32_t)k);
    for (int y = 0; y < I(int32_t, ISO_MAP_H); y++)
        for (int x = 0; x < I(int32_t, ISO_MAP_W); x++)
            set_tile(x, y, ground_tile());
    IsoRescanMap(g_iso);
    IsoRefreshScreen(g_iso);
    message("Cleared.");
}

/* EXIT, twice: the match ends (as lost: the script goes on to the statistics and the
 * menus; the game's own Escape waits for the frozen ticks) */
static void editor_exit(void)
{
    if (iso_time_ms() - g_exit_at > 4000) {
        g_exit_at = iso_time_ms();
        message("EXIT again to leave the editor (what is not saved is lost).");
        return;
    }
    g_exit_at = 0;
    plat_overlay_set(NULL);
    game_over(0, 0);
}

/* a key while the name is being typed: taken (letters, digits, - and _; backspace; return
 * or escape ends) */
int editor_key(uint32_t msg, uintptr_t wp)
{
    if (!g_name_focus || !editor_active())
        return 0;
    if (msg == PLAT_WM_CHAR) {
        int n = (int)crt_strlen(g_name), c = (int)wp;
        if (c == 8 && n)
            g_name[n - 1] = 0;
        else if (c == 13 || c == 27)
            g_name_focus = 0;
        else if (n + 1 < (int)sizeof g_name && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                                (c >= '0' && c <= '9') || c == '-' || c == '_'))
            g_name[n] = (char)c, g_name[n + 1] = 0;
        plat_overlay_dirty();
    }
    return msg == PLAT_WM_CHAR || msg == PLAT_WM_KEYDOWN || msg == PLAT_WM_KEYUP;
}

/* a click on the panel (the engine's click hook: before the interface's buttons) */
static int __cdecl editor_panel_click(int x, int y, int button)
{
    int pr[4];
    if (!editor_active() || !IP(void *, ISO_MAP) || iso_time_ms() - g_frame_at > 500 || !g_sw)
        return 0;
    x += g_ox, y += g_oy; /* (to the screen) */
    panel_rect(pr);
    if (y < pr[1]) {
        g_name_focus = 0;
        return 0;
    }
    (void)button;
    int shown = boxes_shown(pr), y0 = pr[1] + TAB_H + 4;
    g_name_focus = 0;
    if (y < pr[1] + TAB_H && x >= NAME_X(pr) && x < NAME_X(pr) + NAME_W) {
        g_name_focus = 1;
    } else if (y < pr[1] + TAB_H && x >= SAVE_X(pr) && x < SAVE_X(pr) + SAVE_W) {
        editor_save();
    } else if (y < pr[1] + TAB_H && x >= CLEAR_X(pr) && x < CLEAR_X(pr) + CLEAR_W) {
        editor_clear();
    } else if (y < pr[1] + TAB_H && x >= EXIT_X(pr) && x < EXIT_X(pr) + EXIT_W) {
        editor_exit();
    } else if (y < pr[1] + TAB_H) {
        int t = (x - 4) / TAB_STEP;
        if (t >= 0 && t < TABS)
            g_tab = t;
    } else if (x < 20 && y >= y0) {
        g_first[g_tab] -= shown;
    } else if (x >= pr[2] - 20 && y >= y0) {
        g_first[g_tab] += shown;
    } else if (y >= y0 && x >= 20) {
        int b = (x - 20) / (BOX_W + 4), k = g_first[g_tab] + b;
        if (b < shown && (x - 20) % (BOX_W + 4) < BOX_W && k < item_count(g_tab))
            g_pick[g_tab] = k;
    }
    plat_overlay_dirty();
    return 1;
}

static void new_loaded(void);

/* every frame of the editor (from the display loop): the panel is on */
void editor_frame(void)
{
    g_frame_at = iso_time_ms();
    new_loaded();
    pictures_ready();
    thumbs_ready();
    if (!g_hooked) { /* (the engine keeps it; it looks at the editor's state itself) */
        ((void(__cdecl *)(int(__cdecl *)(int, int, int)))imp_RtSetClickHook)(editor_panel_click);
        g_hooked = 1;
    }
    plat_overlay_set(editor_draw);
}

/* the slot of the object (not a start place: any) at the middle (x, y), or -1 */
static int object_at(int x, int y)
{
    for (int k = OBJ_SLOTS - 1; k >= 0; k--)
        if (P(int32_t, OBJ(k), 0) > 0 && P(int16_t, OBJ(k), 4) == x && P(int16_t, OBJ(k), 6) == y)
            return k;
    return -1;
}

static int starts_count(void)
{
    int n = 0;
    for (int k = 0; k < OBJ_SLOTS; k++)
        n += P(int32_t, OBJ(k), 0) > 0 && P(uint16_t, OBJ(k), 8) >= START_FIRST &&
             P(uint16_t, OBJ(k), 8) < START_FIRST + STARTS;
    return n;
}

/* the chosen object at the cell with its corner at (x, y), in place of one there */
static void place_object(int item, int x, int y)
{
    int k = object_at(x + 0x20, y + 0x10);
    if (k >= 0)
        IsoDeleteObjectC(g_iso, (uint32_t)k);
    if (item == ITEM_WELL) {
        IsoAddEnergyWellC(g_iso, x, y, WELL_AMOUNT, WELL_AMOUNT, WELL_INTERVAL, I(uint16_t, 0xc340), 1);
    } else if (item == ITEM_START) {
        int n = starts_count();
        if (n < STARTS)
            IsoAddObjectC(g_iso, START_FIRST + n, x, y, 0x100u << n, -1, -1);
    } else {
        IsoAddObjectC(g_iso, g_obj_type[item - ITEM_OBJECTS], x, y, g_obj_flags[item - ITEM_OBJECTS], -1, -1);
    }
}

/* a left click on the map (the left button came up): placing; 1 when taken */
int editor_click(void)
{
    if (!editor_active())
        return 0;
    pictures_ready();
    if (!item_count(g_tab))
        return 1;
    int x = I(int32_t, 0xd76d) + I(int32_t, 0xcd82), y = I(int32_t, 0xd771) + I(int32_t, 0xcd86), cx, cy;
    IsoVTilePos(g_iso, &x, &y, &cx, &cy);
    if (!on_map(x, y))
        return 1;
    if (g_tab == TAB_PICTURES) {
        place_picture(g_pick[g_tab], x, y);
    } else if (g_tab == TAB_OBJECTS) {
        place_object(g_pick[g_tab], cx, cy); /* (cx, cy: the cell's corner) */
    } else {
        int t = g_singles[g_pick[g_tab]];
        set_tile(x, y, t == GROUND ? ground_tile() : t);
        IsoRescanMap(g_iso);
        IsoRefreshScreen(g_iso);
    }
    return 1;
}

/* a right click on the map: the object at the mouse's cell goes (a start place: the
 * later ones move up a number) */
int editor_right_click(void)
{
    if (!editor_active())
        return 0;
    int x = I(int32_t, 0xd76d) + I(int32_t, 0xcd82), y = I(int32_t, 0xd771) + I(int32_t, 0xcd86), cx, cy;
    IsoVTilePos(g_iso, &x, &y, &cx, &cy);
    int k = object_at(cx + 0x20, cy + 0x10);
    if (k < 0)
        return 1;
    IsoDeleteObjectC(g_iso, (uint32_t)k);
    for (int j = 0, n = 0; j < OBJ_SLOTS; j++) { /* (the start places: numbers again) */
        uint16_t type = P(uint16_t, OBJ(j), 8);
        if (P(int32_t, OBJ(j), 0) > 0 && type >= START_FIRST && type < START_FIRST + STARTS) {
            P(uint16_t, OBJ(j), 8) = (uint16_t)(START_FIRST + n);
            P(uint16_t, OBJ(j), 0xa) = (uint16_t)(0x100u << n);
            n++;
        }
    }
    return 1;
}

/* ---- new maps ----
 * In the editor's mode the lobby's map list starts with blank maps, one for each tile set
 * and size ("New Grassland Medium": Small 64x128, Medium 128x256, Large 256x256, Huge
 * 256x512, width in cells and height in rows as the shipped maps have them). When the host picks one (map_send_info), its files are written under that name in
 * the maps folder: the map (random ground of the set, two start places) and its description
 * (the shipped 2_2Prong's records without its energy wells, the map's name in LOAD_MAP).
 * They go at the editor's first frame, when another map is picked, and when the list is
 * made (left behind when the game ended before). */
#define NEW_TEMPLATE "2_2Prong.sdc"
#define FILES_AT 0x18f0
#define FILE_COUNT I(int32_t, 0x179f)
static const char *const set_names[4] = {"Desert", "Arctic", "Volcanic", "Grassland"}; /* (the lobby's names) */
static const int new_order[4] = {3, 0, 1, 2};
static const uint16_t new_w[] = {64, 128, 256, 256}, new_h[] = {128, 256, 256, 512};
static const char *const size_names[] = {"Small", "Medium", "Large", "Huge"}; /* (the list shows 20 letters;
                                                                             the lobby gives the size) */
#define NEW_SIZES ((int)(sizeof new_w / sizeof *new_w))
#define NEW_COUNT (4 * NEW_SIZES)
static char g_new_made[0x104]; /* the blank map whose files are written (its list name) */

static void new_name(int i, char *out)
{
    str_printf(out, "New %s %s", set_names[new_order[i / NEW_SIZES]], size_names[i % NEW_SIZES]);
}

/* which blank map `name` (without or with an ending) is, or -1 */
static int new_index(const char *name)
{
    char n[40];
    if (crt_strncmp(name, "New ", 4))
        return -1;
    for (int i = 0; i < NEW_COUNT; i++) {
        new_name(i, n);
        size_t len = crt_strlen(n);
        if (!crt_strncmp(name, n, len) && (!name[len] || name[len] == '.'))
            return i;
    }
    return -1;
}

/* the blank map's two files deleted */
static void new_remove(const char *name)
{
    char path[0x104];
    map_path(name, path, 1);
    plat_file_delete(path);
    map_path(name, path, 0);
    plat_file_delete(path);
}

static void new_forget(void)
{
    if (g_new_made[0])
        new_remove(g_new_made);
    g_new_made[0] = 0;
}

/* the map list (IsoBuildFileList, before the network saves are added): without blank
 * maps' files left behind; in the editor's mode the blank maps first */
void editor_list_files(void)
{
    uint8_t *files = IP(uint8_t *, FILES_AT);
    int32_t n = FILE_COUNT, kept = 0;
    if (!files)
        return;
    for (int32_t i = 0; i < n; i++) {
        char *name = (char *)files + i * 0x104;
        if (new_index(name) >= 0) {
            new_remove(name);
            continue;
        }
        if (kept != i)
            memcpy(files + kept * 0x104, name, 0x104);
        kept++;
    }
    FILE_COUNT = kept;
    g_new_made[0] = 0;
    if (!editor_active())
        return;
    uint8_t *list = winmalloc((SIZE_T)(kept + NEW_COUNT) * 0x104, 1);
    if (!list)
        return;
    for (int i = 0; i < NEW_COUNT; i++) {
        new_name(i, (char *)list + i * 0x104);
        str_cat((char *)list + i * 0x104, ".wxm");
    }
    memcpy(list + NEW_COUNT * 0x104, files, (size_t)kept * 0x104);
    winfree(files);
    IP_SET(uint8_t *, FILES_AT, list);
    FILE_COUNT = kept + NEW_COUNT;
}

/* the lobby's info for list entry `name` (no ending) when it is a blank map: its title and
 * tile set, players, height, width (as a map header gives them) */
int editor_new_info(const char *name, char *title, uint32_t *info)
{
    int i = editor_active() ? new_index(name) : -1;
    if (i < 0)
        return 0;
    new_name(i, title);
    info[0] = (uint32_t)new_order[i / NEW_SIZES];
    info[1] = 2;
    info[2] = new_h[i % NEW_SIZES];
    info[3] = new_w[i % NEW_SIZES];
    return 1;
}

static int write_all(const char *path, const void *a, uint32_t na, const void *b, uint32_t nb, const void *c,
                     uint32_t nc)
{
    PlatMmio f = plat_mmio_open((char *)path, 0x1001);
    if (!f)
        return 0;
    LONG got = plat_mmio_write(f, (const char *)a, (LONG)na);
    if (nb)
        got += plat_mmio_write(f, (const char *)b, (LONG)nb);
    if (nc)
        got += plat_mmio_write(f, (const char *)c, (LONG)nc);
    plat_mmio_close(f);
    return (uint32_t)got == na + nb + nc;
}

/* blank map `i`'s files, named `name` (with its ending): 1 if written */
static int new_write(int i, const char *name)
{
    int set = new_order[i / NEW_SIZES];
    uint32_t w = new_w[i % NEW_SIZES], ht = new_h[i % NEW_SIZES], ncells = w * ht;
    char path[0x104];
    /* the description: the template's records without the energy wells (600), the map's
     * name in LOAD_MAP (70) */
    map_path(NEW_TEMPLATE, path, 1);
    PlatMmio f = plat_mmio_open(path, 0);
    if (!f)
        return 0;
    uint8_t sh[0x18];
    LONG got = plat_mmio_read(f, (HPSTR)sh, 0x18);
    uint32_t n = P(uint32_t, sh, 0x14);
    uint8_t *rec = got == 0x18 && n && n < 0x1000 ? winmalloc(n * 0x5a, 1) : NULL;
    if (!rec || plat_mmio_read(f, (HPSTR)rec, (LONG)(n * 0x5a)) != (LONG)(n * 0x5a)) {
        plat_mmio_close(f);
        if (rec)
            winfree(rec);
        return 0;
    }
    plat_mmio_close(f);
    uint32_t kept = 0;
    for (uint32_t r = 0; r < n; r++) {
        uint8_t *q = rec + r * 0x5a;
        if (P(int32_t, q, 4) == 600)
            continue;
        if (P(int32_t, q, 4) == 0x46 && P(int32_t, q, 0) == 0x28) {
            memset(q + 10, 0, 0x5a - 10);
            crt_strncpy((char *)q + 10, name, 0x5a - 11);
        }
        if (kept != r)
            memcpy(rec + kept * 0x5a, q, 0x5a);
        kept++;
    }
    sh[6] = (uint8_t)set;
    sh[7] = 2;
    P(uint16_t, sh, 8) = (uint16_t)ht;
    P(uint16_t, sh, 0xa) = (uint16_t)w;
    P(uint32_t, sh, 0x14) = kept;
    map_path(name, path, 0);
    int ok = write_all(path, sh, 0x18, rec, kept * 0x5a, NULL, 0);
    winfree(rec);
    if (!ok)
        return 0;
    /* the map: random ground, two start places (objects of 12 bytes: used, the cell's
     * corner + (0x20, 0x10) with the map's middle at (0, 0), type, flags); no tile list (the editor loads the whole library),
     * no choke points (made when it is saved) */
    uint8_t h[0x80] = {0}, objs[2 * 12] = {0};
    uint32_t *cells = winmalloc(ncells * 4, 1);
    if (!cells)
        return 0;
    for (uint32_t c = 0; c < ncells; c++)
        cells[c] = (uint32_t)(ground_first[set] + (int)(crt_rand() % (uint32_t)ground_n[set]));
    for (int k = 0; k < 2; k++) {
        int cx = (int)w * (1 + 2 * k) / 4, cy = (int)ht * (1 + 2 * k) / 4;
        uint8_t *o = objs + k * 12;
        P(int32_t, o, 0) = 1;
        P(int16_t, o, 4) = (int16_t)(64 * cx + 32 * (cy & 1) - 32 * (int)w + 0x20); /* (the map's middle: 0, 0) */
        P(int16_t, o, 6) = (int16_t)(16 * cy - 8 * (int)ht + 0x10);
        P(uint16_t, o, 8) = (uint16_t)(START_FIRST + k);
        P(uint16_t, o, 0xa) = (uint16_t)(0x100u << k);
    }
    crt_strcpy((char *)h, (const char *)ORIG_PTR(0x101314c0)); /* "WXM" */
    h[4] = 1;
    h[5] = 5;
    str_copy((char *)h + 6, "New map");
    h[0x2e] = (uint8_t)set;
    h[0x2f] = 2;
    P(uint16_t, h, 0x38) = (uint16_t)ht;
    P(uint16_t, h, 0x3a) = (uint16_t)w;
    P(uint32_t, h, 0x3e) = ncells * 4;
    P(uint32_t, h, 0x42) = 0x80;
    P(uint32_t, h, 0x46) = ncells * 4;
    P(uint32_t, h, 0x4c) = sizeof objs;
    P(uint32_t, h, 0x50) = 0x80 + ncells * 4;
    P(uint32_t, h, 0x54) = sizeof objs;
    P(uint32_t, h, 0x5e) = P(uint32_t, h, 0x6c) = 0x80 + ncells * 4 + sizeof objs;
    map_path(name, path, 1);
    ok = write_all(path, h, 0x80, cells, ncells * 4, objs, sizeof objs);
    winfree(cells);
    return ok;
}

/* the host's lobby uses map `name` (its .wxm or its description: map_send_info, the
 * description loaded at the start): a blank map's files written */
void editor_map_chosen(const char *name)
{
    char wxm[0x104];
    int i = name && editor_active() ? new_index(name) : -1;
    if (i < 0)
        return;
    new_name(i, wxm);
    str_cat(wxm, ".wxm");
    if (!crt_strcmpi(wxm, g_new_made))
        return;
    new_forget();
    if (new_write(i, wxm))
        crt_strncpy(g_new_made, wxm, sizeof g_new_made - 1);
}

/* at the editor's first frame on a blank map: its files go (loaded), and it gets the path
 * table (the AI's choke points; made from the terrain when saved) */
static void new_loaded(void)
{
    if (!g_new_made[0])
        return;
    new_forget();
    if (!IP(void *, 0xe113))
        path_table_init();
}
