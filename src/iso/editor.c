/* (ours) The map editor (docs/MAPEDITOR.md): the editor mode of a running map, and the
 * terrain pictures.
 *
 * In the editor the game's ticks stop (IsoMovementLoop) while the display goes on, the
 * whole tile library is loaded (not only the map's tiles), and a click on the map places
 * the chosen picture.
 *
 * The pictures (the original editor's "super tiles") are recovered at run time from how
 * the maps in the game folder use the tiles of the map's tile set: tile t+1 lies one cell
 * south-east of t, a picture's next row one cell south-west of t at t+k (1 <= k <= 40).
 * For every tile, when at least 60% of the cells south-east of it hold t+1 (south-west:
 * t+k) in the maps, the two are linked; the links join the tiles into pictures, each tile
 * at its lattice place (u, v) (cell (x, y) is lattice (2x + (y & 1), y); a step south-east
 * is (1, 1), south-west (-1, 1)). Tiles below 100 are ground and markers. */
#include <stdio.h> /* SEEK_SET */
#include "iso_core.h"
#include "editor.h"
#include "maptiles.h"
#include "screen.h"
#include "crt.h"
#include "platform.h"
#include "strfmt.h"
#include "imports.h"

#define SW_MAX 40
#define FIRST_TILE 100

typedef struct {
    uint16_t tile;
    int16_t u, v; /* from the picture's first tile */
} PicCell;

typedef struct {
    int first, n;     /* into g_cells */
    int u0, v0, u1, v1; /* bounds */
} Picture;

static int g_tileset = -1, g_pic_n, g_pick;
static Picture *g_pics;
static PicCell *g_cells;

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
    plat_mmio_close(f);
}

static void pictures_free(void)
{
    if (g_pics)
        winfree(g_pics);
    if (g_cells)
        winfree(g_cells);
    g_pics = NULL, g_cells = NULL, g_pic_n = 0, g_tileset = -1;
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
    if (!c || !down || !seen || !pu || !pv || !stack || !g_pics || !g_cells)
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
        Picture *p = &g_pics[g_pic_n++];
        *p = (Picture){first, n, 0x7fff, 0x7fff, -0x7fff, -0x7fff};
        for (int i = first; i < first + n; i++) {
            PicCell *q = &g_cells[i];
            p->u0 = q->u < p->u0 ? q->u : p->u0, p->u1 = q->u > p->u1 ? q->u : p->u1;
            p->v0 = q->v < p->v0 ? q->v : p->v0, p->v1 = q->v > p->v1 ? q->v : p->v1;
        }
    }
#undef RIGHT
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

/* a left click on the map (the left button came up): placing; 1 when taken */
int editor_click(void)
{
    if (!editor_active())
        return 0;
    pictures_ready();
    if (!g_pic_n)
        return 1;
    int x = I(int32_t, 0xd76d) + I(int32_t, 0xcd82), y = I(int32_t, 0xd771) + I(int32_t, 0xcd86), cx, cy;
    IsoVTilePos(g_iso, &x, &y, &cx, &cy);
    place_picture(g_pick % g_pic_n, x, y);
    return 1;
}

/* a right click: the next picture (for now) */
int editor_right_click(void)
{
    if (!editor_active())
        return 0;
    pictures_ready();
    if (g_pic_n)
        g_pick = (g_pick + 1) % g_pic_n;
    return 1;
}
