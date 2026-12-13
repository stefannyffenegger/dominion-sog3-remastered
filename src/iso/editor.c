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
    if (g_singles)
        winfree(g_singles);
    g_pics = NULL, g_cells = NULL, g_singles = NULL, g_pic_n = 0, g_single_n = 0, g_tileset = -1;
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

enum { TAB_PICTURES, TAB_TILES, TABS };
static const char *const tab_names[TABS] = {"PICTURES", "TILES"};
static int g_tab, g_pick[TABS], g_first[TABS]; /* the chosen item, the first shown */
static uint32_t g_frame_at;                     /* the last editor frame (iso_time_ms) */
static int g_hooked;
static int32_t g_ox, g_oy, g_sw, g_sh; /* the screen: the engine's origin on it, its size */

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

static int item_count(int tab) { return tab == TAB_PICTURES ? g_pic_n : g_single_n; }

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
        int x = 6 + t * 90;
        if (t == g_tab)
            fill(cv, x - 2, pr[1] + 2, x + 84, pr[1] + TAB_H, 0x8a6a30, 256);
        plat_overlay_text(x + 2, pr[1] + 4, t == g_tab ? 0x000000 : 0xd8c088, tab_names[t]);
    }
    str_copy(text, "MAP MAKER");
    plat_overlay_text(pr[2] - 8 * 10, pr[1] + 4, 0x8a6a30, text);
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
        str_printf(text, "Picture %d of %d.  Left click: place.  Wheel or < >: more.", g_pick[g_tab] + 1, n);
    else
        str_printf(text, "Tile %d of %d.  Left click: place.", g_pick[g_tab] + 1, n);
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
    /* (sx, sy: the cell's corner less 0xd709/0xd71e; the mouse's point went in less the
     * scroll and plus those) */
    sx += -I(int32_t, 0xcd82) + g_ox, sy += -I(int32_t, 0xcd86) + g_oy;
    int clip[4] = {0, 0, cv->w, pr[1]};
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

/* the overlay: while the editor's map is up (no frame for a while, as in the game's menu
 * or after the match: gone) */
static void editor_draw(uint32_t *frame, uint32_t w, uint32_t h, int32_t ox, int32_t oy, const uint32_t *pal)
{
    if (!editor_active() || !IP(void *, ISO_MAP) || iso_time_ms() - g_frame_at > 500) {
        plat_overlay_set(NULL);
        return;
    }
    g_ox = ox, g_oy = oy, g_sw = (int32_t)w, g_sh = (int32_t)h;
    Canvas cv = {frame, (int)w, (int)h, (int)w};
    pictures_ready();
    lib_ready();
    draw_ghost(&cv, pal);
    draw_panel(&cv, pal);
}

/* a click on the panel (the engine's click hook: before the interface's buttons) */
static int __cdecl editor_panel_click(int x, int y, int button)
{
    int pr[4];
    if (!editor_active() || !IP(void *, ISO_MAP) || iso_time_ms() - g_frame_at > 500 || !g_sw)
        return 0;
    x += g_ox, y += g_oy; /* (to the screen) */
    panel_rect(pr);
    if (y < pr[1])
        return 0;
    (void)button;
    int shown = boxes_shown(pr), y0 = pr[1] + TAB_H + 4;
    if (y < pr[1] + TAB_H) {
        int t = (x - 4) / 90;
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

/* every frame of the editor (from the display loop): the panel is on */
void editor_frame(void)
{
    g_frame_at = iso_time_ms();
    if (!g_hooked) { /* (the engine keeps it; it looks at the editor's state itself) */
        ((void(__cdecl *)(int(__cdecl *)(int, int, int)))imp_RtSetClickHook)(editor_panel_click);
        g_hooked = 1;
    }
    plat_overlay_set(editor_draw);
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
    if (g_tab == TAB_PICTURES) {
        place_picture(g_pick[g_tab], x, y);
    } else {
        int t = g_singles[g_pick[g_tab]];
        set_tile(x, y, t == GROUND ? ground_tile() : t);
        IsoRescanMap(g_iso);
        IsoRefreshScreen(g_iso);
    }
    return 1;
}

/* a right click on the map: nothing yet (taken, so no popup) */
int editor_right_click(void) { return editor_active(); }
