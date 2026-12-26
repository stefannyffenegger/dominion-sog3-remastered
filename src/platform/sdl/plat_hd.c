/* (ours) The HD renderer's twins (docs/PHASE3_PLAN.md, step 2): for each 8-bit picture the
 * engine draws into (a DirectDraw surface's memory, or a bitmap such as the terrain), a twin
 * at twice the size. A twin belongs to the memory block, not to the surface: a flip rotates
 * the blocks along the chain, and each block's twin goes with it.
 *
 * The twin holds palette indices, 2x2 per pixel of the block (milestone 1). Whatever draws
 * into a block can replay its drawing into the twin (plat_hd_written: the area doubled);
 * what doesn't is found when the frame is shown: a pixel whose 8-bit value differs from its
 * twin's top left was written by something not replayed, and is taken from the 8-bit
 * picture (plat_display.c, compose). Off without an HD pack (plat_hd_on).
 *
 * Milestone 3, true colour: a twin can also have a colour layer, a 0xffrrggbb per pixel of
 * the twin, where a pack's replacement sprite was drawn (top byte 0: none, the palette's
 * colour of the index is shown). Every write to the twin's indices clears it, except a
 * shadow, which darkens it as the palette's shadow darkened the index. */
#include "sdl_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stddef.h>

#define MAX_TWINS 32

typedef struct Twin {
    const uint8_t *bits; /* the block (its first row's address) */
    int32_t pitch;       /* bytes per row */
    uint32_t w, h;       /* in pixels, 8 bits each */
    uint8_t *hd;         /* 2w x 2h, 2 * pitch bytes per row */
    uint32_t *rgb;       /* the colour layer, as hd; NULL until a replacement is drawn */
} Twin;

/* the colour layer of 2w x 2h of the twin's pixels from (2x, 2y) cleared */
static void rgb_clear(Twin *t, uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    if (!t->rgb)
        return;
    for (uint32_t r = 2 * y; r < 2 * (y + h) && r < 2 * t->h; r++)
        memset(t->rgb + (size_t)r * (size_t)(2 * t->pitch) + 2 * (size_t)x, 0, 8 * (size_t)w);
}

static Twin g_twins[MAX_TWINS];
static int g_twin_n;

static char g_pack_dir[1200], g_export_dir[1200];

static size_t packs_init(void);

/* on with a pack ([Remastered] HDPack in Dominion.ini: a folder's name in the game folder's
 * hd folder, or a full path; none: off) that has anything in it. For tests: $DOMINION_HD
 * turns it on without one, $DOMINION_HD_PACK is a pack's path, $DOMINION_HD_EXPORT a folder
 * to write the drawn sprites to */
int plat_hd_on(void)
{
    static int on = -1;
    if (on < 0) {
        on = 0; /* (while it is found out) */
        const char *p = SDL_getenv("DOMINION_HD_PACK"), *e = SDL_getenv("DOMINION_HD_EXPORT");
        char v[1024];
        if (e)
            SDL_snprintf(g_export_dir, sizeof g_export_dir, "%s", e);
        if (p) {
            SDL_snprintf(g_pack_dir, sizeof g_pack_dir, "%s", p);
        } else if (plat_ini_string("Remastered", "HDPack", "none", v, sizeof v, "Dominion.ini") &&
                   SDL_strcasecmp(v, "none") != 0) {
            /* (the game may change its folder later: a full path) */
            char *cwd = SDL_GetCurrentDirectory(); /* ends with a separator */
            if (v[0] == '/' || v[0] == '\\' || (v[0] && v[1] == ':'))
                SDL_snprintf(g_pack_dir, sizeof g_pack_dir, "%s", v);
            else
                SDL_snprintf(g_pack_dir, sizeof g_pack_dir, "%shd/%s", cwd ? cwd : "", v);
            SDL_free(cwd);
        }
        on = packs_init() || e || SDL_getenv("DOMINION_HD");
    }
    return on;
}

uint8_t *plat_hd_register(const void *bits, int32_t pitch, uint32_t w, uint32_t h)
{
    if (!plat_hd_on() || !bits || pitch <= 0 || !w || !h)
        return NULL;
    for (int i = 0; i < g_twin_n; i++)
        if (g_twins[i].bits == bits)
            return g_twins[i].hd;
    if (g_twin_n == MAX_TWINS)
        return NULL;
    uint8_t *hd = calloc((size_t)pitch * 4, h);
    if (!hd)
        return NULL;
    Twin *t = &g_twins[g_twin_n++];
    t->bits = bits, t->pitch = pitch, t->w = w, t->h = h, t->hd = hd, t->rgb = NULL;
    /* the block's picture so far, doubled */
    plat_hd_written(bits, pitch, w, h);
    return hd;
}

void plat_hd_unregister(const void *bits)
{
    for (int i = 0; i < g_twin_n; i++)
        if (g_twins[i].bits == bits) {
            free(g_twins[i].hd);
            free(g_twins[i].rgb);
            g_twins[i] = g_twins[--g_twin_n];
            return;
        }
}

/* the twin of the block holding p, and p's pixel in it; NULL if none */
static Twin *find(const void *p, uint32_t *x, uint32_t *y)
{
    const uint8_t *a = p;
    for (int i = 0; i < g_twin_n; i++) {
        Twin *t = &g_twins[i];
        if (a < t->bits || a >= t->bits + (size_t)t->pitch * t->h)
            continue;
        size_t off = (size_t)(a - t->bits);
        *y = (uint32_t)(off / (size_t)t->pitch);
        *x = (uint32_t)(off % (size_t)t->pitch);
        return *x < t->w ? t : NULL;
    }
    return NULL;
}

uint8_t *plat_hd_twin(const void *bits)
{
    for (int i = 0; i < g_twin_n; i++)
        if (g_twins[i].bits == bits)
            return g_twins[i].hd;
    return NULL;
}

/* w x h pixels from p (rows `pitch` bytes apart; negative for a bottom-up bitmap) were
 * written: their twin's pixels become them, doubled */
void plat_hd_written(const void *p, int32_t pitch, uint32_t w, uint32_t h)
{
    if (!g_twin_n || !p)
        return;
    const uint8_t *row = p;
    for (uint32_t i = 0; i < h; i++, row += pitch) {
        uint32_t x, y;
        Twin *t = find(row, &x, &y);
        if (!t)
            continue;
        uint32_t n = w < t->w - x ? w : t->w - x;
        uint8_t *d0 = t->hd + (size_t)(2 * y) * (size_t)(2 * t->pitch) + 2 * (size_t)x, *d1 = d0 + 2 * t->pitch;
        for (uint32_t k = 0; k < n; k++) {
            const uint8_t c = row[k];
            d0[2 * k] = d0[2 * k + 1] = d1[2 * k] = d1[2 * k + 1] = c;
        }
        rgb_clear(t, x, y, n, 1);
    }
}

/* Before a replayed draw over w x h pixels from p: a pixel whose twin no longer matches
 * was written since by something not replayed (text, say), and its twin takes it now,
 * doubled, so the replay draws over what the 8-bit picture has */
void plat_hd_sync(const void *p, int32_t pitch, uint32_t w, uint32_t h)
{
    if (!g_twin_n || !p)
        return;
    const uint8_t *row = p;
    for (uint32_t i = 0; i < h; i++, row += pitch) {
        uint32_t x, y;
        Twin *t = find(row, &x, &y);
        if (!t)
            continue;
        uint32_t n = w < t->w - x ? w : t->w - x;
        uint8_t *d0 = t->hd + (size_t)(2 * y) * (size_t)(2 * t->pitch) + 2 * (size_t)x, *d1 = d0 + 2 * t->pitch;
        for (uint32_t k = 0; k < n; k++) {
            const uint8_t c = row[k];
            if (d0[2 * k] != c) {
                d0[2 * k] = d0[2 * k + 1] = d1[2 * k] = d1[2 * k + 1] = c;
                rgb_clear(t, x + k, y, 1, 1);
            }
        }
    }
}

/* the twin's rows at 2x: a fill (color) or a copy from another block's twin, as the 8-bit
 * operation did it */
void hd_fill(const void *bits, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t color)
{
    for (int i = 0; i < g_twin_n; i++) {
        Twin *t = &g_twins[i];
        if (t->bits != bits)
            continue;
        for (int32_t r = 2 * y; r < 2 * (y + h); r++)
            memset(t->hd + (size_t)r * (size_t)(2 * t->pitch) + 2 * (size_t)x, color, 2 * (size_t)w);
        rgb_clear(t, (uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h);
        return;
    }
}

void hd_copy(const void *dbits, int32_t dx, int32_t dy, const void *sbits, int32_t sx, int32_t sy, int32_t w, int32_t h)
{
    const uint8_t *s = plat_hd_twin(sbits);
    uint8_t *d = plat_hd_twin(dbits);
    Twin *dt = NULL, *st = NULL;
    for (int i = 0; i < g_twin_n; i++) {
        if (g_twins[i].bits == dbits)
            dt = &g_twins[i];
        if (g_twins[i].bits == sbits)
            st = &g_twins[i];
    }
    if (!dt)
        return;
    if (!s || !st) { /* a source without a twin: the copied area as the 8-bit copy left it */
        plat_hd_written(dt->bits + (size_t)dy * (size_t)dt->pitch + (size_t)dx, dt->pitch, (uint32_t)w, (uint32_t)h);
        return;
    }
    /* row by row, top down, as the 8-bit copy did (memmove per row): within one block,
     * doubled rows overlap the way the 8-bit ones did */
    for (int32_t r = 0; r < 2 * h; r++)
        memmove(d + (size_t)(2 * dy + r) * (size_t)(2 * dt->pitch) + 2 * (size_t)dx,
                s + (size_t)(2 * sy + r) * (size_t)(2 * st->pitch) + 2 * (size_t)sx, 2 * (size_t)w);
    if (st->rgb && !dt->rgb)
        dt->rgb = calloc((size_t)dt->pitch * 4, (size_t)dt->h * 4);
    if (!st->rgb || !dt->rgb) {
        rgb_clear(dt, (uint32_t)dx, (uint32_t)dy, (uint32_t)w, (uint32_t)h);
        return;
    }
    for (int32_t r = 0; r < 2 * h; r++)
        memmove(dt->rgb + (size_t)(2 * dy + r) * (size_t)(2 * dt->pitch) + 2 * (size_t)dx,
                st->rgb + (size_t)(2 * sy + r) * (size_t)(2 * st->pitch) + 2 * (size_t)sx, 8 * (size_t)w);
}

/* ---- packs (milestone 3) ---- */

static uint32_t g_lut[256]; /* the last frame's palette, as it is without a fade */
static uint8_t *g_old;      /* a sprite's area before its replay */
static size_t g_old_size;
static int g_have_old; /* taken for the sprite being drawn */

int plat_hd_packs_on(void) { return plat_hd_on() && (g_pack_dir[0] || g_export_dir[0]); }

static uint32_t g_lut_gen = 1; /* counts its changes */

static uint32_t blend(uint32_t a, uint32_t under)
{
    uint32_t al = a >> 24, r = 0;
    if (al == 255)
        return a & 0xffffff;
    for (int sh = 0; sh <= 16; sh += 8)
        r |= (((a >> sh & 255) * al + (under >> sh & 255) * (255 - al) + 127) / 255) << sh;
    return r;
}

static Twin *twin_of(const void *bits)
{
    for (int i = 0; i < g_twin_n; i++)
        if (g_twins[i].bits == bits)
            return &g_twins[i];
    return NULL;
}

/* ---- shadows ----
 * The original darkens what lies under a shadow through a table, or sets every other pixel
 * black; both make noise of true colours. The colour layer is darkened evenly instead, by
 * the table's mean (dithered: by half), within an outline smoothed like the sprite's. */
const uint8_t *plat_hd_shade(uint32_t w, uint32_t h, const uint16_t *src)
{
    /* a bell of 0.8 pixels: the original's columns (rows) -2..2 from the left and right half */
    static const uint8_t bell[2][5] = {{6, 41, 61, 19, 1}, {1, 19, 61, 41, 6}};
    size_t i = 0;
    const size_t n = (size_t)w * h;
    while (i < n && src[i] >> 8 != 1)
        i++;
    uint8_t *out = i < n ? calloc(n, 4) : NULL;
    if (!out)
        return NULL;
    for (int32_t y = 0; y < (int32_t)h; y++)
        for (int32_t x = 0; x < (int32_t)w; x++)
            for (int q = 0; q < 4; q++) {
                uint32_t in = 0, all = 0;
                for (int32_t v = -2; v <= 2; v++)
                    for (int32_t u = -2; u <= 2; u++) {
                        const int inside = x + u >= 0 && y + v >= 0 && x + u < (int32_t)w && y + v < (int32_t)h;
                        const uint32_t kind = inside ? src[(size_t)(y + v) * w + (size_t)(x + u)] >> 8 : 0;
                        const uint32_t k = (uint32_t)bell[q & 1][u + 2] * bell[q >> 1][v + 2];
                        if (kind == 3) /* the sprite: its shadow goes on under it */
                            continue;
                        all += k, in += kind == 1 ? k : 0;
                    }
                /* steeper: none under a fifth, full from four fifths */
                const int32_t c = all ? (int32_t)(in * 425 / all) - 85 : 0;
                out[(2 * (size_t)y + (size_t)(q >> 1)) * 2 * w + 2 * (size_t)x + (size_t)(q & 1)] =
                    (uint8_t)(c < 0 ? 0 : c > 255 ? 255 : c);
            }
    return out;
}

/* what a full shadow leaves of each channel, 0-256 */
static const uint32_t *shadow_keeps(const uint32_t *table)
{
    static uint32_t keep[3] = {128, 128, 128};
    static const uint32_t half[3] = {128, 128, 128}, *last;
    static uint32_t gen;
    if (!table)
        return half;
    if (table != last || gen != g_lut_gen) {
        for (int k = 0; k < 3; k++) {
            uint32_t lit = 0, dark = 0;
            for (int i = 0; i < 256; i++)
                lit += g_lut[i] >> (8 * k) & 255, dark += g_lut[table[i] & 255] >> (8 * k) & 255;
            keep[k] = lit && dark < lit ? (dark << 8) / lit : 128;
        }
        last = table, gen = g_lut_gen;
    }
    return keep;
}

static uint32_t darken(uint32_t c, uint32_t shade, const uint32_t *keep)
{
    uint32_t r = 0;
    for (int k = 0; k < 3; k++) /* shade 255 -> 256 */
        r |= ((c >> (8 * k) & 255) * (65536 - (shade + (shade >> 7)) * (256 - keep[k])) >> 16) << (8 * k);
    return r;
}

/* one pixel of the twin's colour layer after a sprite's pixel of `kind` was replayed over
 * it: a the replacement's pixel, shade its shadow's strength, `old` the twin's index before.
 * With a replacement (hd) its own outline counts, not the original's: where it is
 * transparent, what was under the sprite shows */
static inline uint32_t sprite_px(uint32_t cur, uint32_t a, int hd, uint32_t kind, uint32_t shade, const uint32_t *keep,
                                 uint8_t old)
{
    if (!hd) {
        if (kind == 3)
            return 0;
        return cur >> 24 && shade ? 0xff000000 | darken(cur, shade, keep) : cur;
    }
    if (a >> 24 == 255)
        return a;
    if (!kind && !shade && !(a >> 24))
        return cur;
    uint32_t under = cur >> 24 ? cur : g_lut[old];
    if (shade)
        under = darken(under, shade, keep);
    return 0xff000000 | blend(a, under);
}

/* ---- team colours ----
 * A team's colour map gives neighbouring palette entries quite different colours, so a
 * replacement can't be tinted pixel by pixel. Each of its pixels takes the change of the
 * original's pixels around it instead (5 x 5), those most that have its colour and lie
 * nearest: a trim changes evenly, what lies beside it doesn't. Made once per replacement
 * and map, and kept (up to TEAM_MAX bytes; then all are dropped and made again). */
#define TEAM_MAX (96u << 20)
#define TEAM_BUCKETS 4096
typedef struct Team {
    struct Team *next;
    const uint32_t *rgba;
    uint64_t map;     /* the map's hash */
    uint32_t lut_gen; /* the palette it was made with */
    uint32_t *px;     /* the replacement in the team's colours; NULL: the map changes nothing */
} Team;
static Team *g_team[TEAM_BUCKETS];
static size_t g_team_bytes;

static int palette_settled(void);

static void team_drop(void)
{
    for (int i = 0; i < TEAM_BUCKETS; i++)
        while (g_team[i]) {
            Team *t = g_team[i];
            g_team[i] = t->next;
            free(t->px);
            free(t);
        }
    g_team_bytes = 0;
}

static void team_paint(uint32_t *out, const PlatHdSprite *s)
{
    enum { SAME = 4096 }; /* colour distances (squared, / 16) told apart */
    static uint16_t like[SAME];
    /* by the distance of the original's column or row, -2..2, from the left or right (upper, lower) half */
    static const uint8_t near_by[2][5] = {{5, 13, 16, 9, 3}, {3, 9, 16, 13, 5}};
    if (!like[0])
        for (int i = 0; i < SAME; i++) { /* 1 / (1 + d / 600)^2 */
            const uint32_t k = 600 + 16 * (uint32_t)i;
            like[i] = (uint16_t)(1 + 4096ull * 360000 / ((uint64_t)k * k));
        }
    const int32_t w = (int32_t)s->src_w, h = (int32_t)s->src_h;
    uint32_t team[256];
    for (int i = 0; i < 256; i++)
        team[i] = g_lut[s->cmap[i] & 255];
    for (int32_t y = 0; y < h; y++)
        for (int32_t x = 0; x < w; x++) {
            /* the original's drawn pixels around it, if any of them changes */
            uint8_t at_x[25], at_y[25], idx[25];
            int n = 0, changes = 0;
            for (int32_t v = y < 2 ? -y : -2; v <= 2 && y + v < h; v++)
                for (int32_t u = x < 2 ? -x : -2; u <= 2 && x + u < w; u++) {
                    const uint16_t c = s->src[(size_t)(y + v) * (size_t)w + (size_t)(x + u)];
                    if (c >> 8 != 3)
                        continue;
                    at_x[n] = (uint8_t)(u + 2), at_y[n] = (uint8_t)(v + 2), idx[n++] = (uint8_t)c;
                    changes |= team[c & 255] != g_lut[c & 255];
                }
            for (int q = 0; changes && q < 4; q++) {
                uint32_t *d = out + (2 * (size_t)y + (size_t)(q >> 1)) * 2 * (size_t)w + 2 * (size_t)x + (q & 1);
                if (!(*d >> 24))
                    continue;
                const int32_t c[3] = {(int32_t)(*d & 255), (int32_t)(*d >> 8 & 255), (int32_t)(*d >> 16 & 255)};
                int64_t sum[3] = {0, 0, 0}, total = 0;
                for (int i = 0; i < n; i++) {
                    const uint32_t from = g_lut[idx[i]], to = team[idx[i]];
                    int32_t dist = 0;
                    for (int k = 0; k < 3; k++) {
                        const int32_t e = c[k] - (int32_t)(from >> (8 * k) & 255);
                        dist += e * e;
                    }
                    const int32_t wt = like[dist / 16 < SAME ? dist / 16 : SAME - 1] * near_by[q & 1][at_x[i]] *
                                       near_by[q >> 1][at_y[i]];
                    total += wt;
                    for (int k = 0; k < 3; k++)
                        sum[k] += (int64_t)wt * ((int32_t)(to >> (8 * k) & 255) - (int32_t)(from >> (8 * k) & 255));
                }
                uint32_t o = *d & 0xff000000;
                for (int k = 0; k < 3; k++) {
                    const int32_t v = c[k] + (int32_t)(sum[k] / total);
                    o |= (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v) << (8 * k);
                }
                *d = o;
            }
        }
}

/* the sprite's replacement in the colours of its map */
static const uint32_t *team_image(const PlatHdSprite *s)
{
    uint64_t map = 0xcbf29ce484222325ull;
    int changes = 0;
    for (uint32_t i = 0; i < 256; i++) {
        map = (map ^ (s->cmap[i] & 255)) * 0x100000001b3ull;
        changes |= (s->cmap[i] & 255) != i;
    }
    if (!changes)
        return s->rgba;
    Team **b = &g_team[((uintptr_t)s->rgba >> 4 ^ map ^ map >> 32) % TEAM_BUCKETS], *t = *b;
    while (t && (t->rgba != s->rgba || t->map != map))
        t = t->next;
    /* one made during a fade is made again once the palette has settled */
    if (t && (t->lut_gen == g_lut_gen || !palette_settled()))
        return t->px ? t->px : s->rgba;
    const size_t bytes = (size_t)s->src_w * s->src_h * 16;
    if (!t) {
        if (g_team_bytes + bytes > TEAM_MAX)
            team_drop();
        if (!(t = calloc(1, sizeof *t)))
            return s->rgba;
        t->rgba = s->rgba, t->map = map, t->next = *b, *b = t;
        g_team_bytes += bytes;
    }
    t->lut_gen = g_lut_gen;
    int used = 0; /* does the sprite have a pixel the map changes? */
    for (size_t i = 0; i < (size_t)s->src_w * s->src_h && !used; i++)
        used = s->src[i] >> 8 == 3 && (s->cmap[s->src[i] & 255] & 255) != (s->src[i] & 255u);
    if (!used) {
        free(t->px);
        t->px = NULL;
        return s->rgba;
    }
    if (!t->px && !(t->px = malloc(bytes)))
        return s->rgba;
    memcpy(t->px, s->rgba, bytes);
    team_paint(t->px, s);
    return t->px;
}

void plat_hd_sprite(const void *bits, const PlatHdSprite *s, int phase)
{
    Twin *t = twin_of(bits);
    if (!t || !s->src)
        return;
    /* the area within the picture */
    int32_t x0 = s->x < 0 ? 0 : s->x, y0 = s->y < 0 ? 0 : s->y;
    int32_t x1 = s->x + (int32_t)s->w, y1 = s->y + (int32_t)s->h;
    x1 = x1 > (int32_t)t->w ? (int32_t)t->w : x1, y1 = y1 > (int32_t)t->h ? (int32_t)t->h : y1;
    if (x0 >= x1 || y0 >= y1)
        return;
    const size_t hp = 2 * (size_t)t->pitch, aw = 2 * (size_t)(x1 - x0);
    if (phase == 0) { /* the indices under it */
        g_have_old = 0;
        if (!t->rgb && !s->rgba)
            return;
        size_t n = aw * 2 * (size_t)(y1 - y0);
        if (n > g_old_size) {
            uint8_t *p = realloc(g_old, n);
            if (!p)
                return;
            g_old = p, g_old_size = n;
        }
        for (int32_t y = 2 * y0; y < 2 * y1; y++)
            memcpy(g_old + (size_t)(y - 2 * y0) * aw, t->hd + (size_t)y * hp + 2 * (size_t)x0, aw);
        g_have_old = 1;
        return;
    }
    if (!g_have_old)
        return;
    if (!t->rgb && !(t->rgb = calloc((size_t)t->pitch * 4, (size_t)t->h * 4)))
        return;
    /* (the source's fields in locals: the stores below could alias them) */
    const uint32_t *rgba = s->effect || !s->rgba ? NULL : s->cmap ? team_image(s) : s->rgba;
    const uint8_t *shade = s->effect ? NULL : s->shade;
    const uint32_t *keep = shadow_keeps(s->shadow);
    const uint16_t *src = s->src;
    const int32_t sx0 = s->sx0, sy0 = s->sy0, dsx = s->dsx, dsy = s->dsy, sxp = s->x, syp = s->y;
    const int32_t sw = (int32_t)s->src_w, sh = (int32_t)s->src_h;
    const size_t rw = 2 * (size_t)sw;
    /* the replacement's column for the twin's left and right half of a pixel */
    const int32_t il = dsx > 0 ? 0 : 1, ir = 1 - il;
    /* the columns whose source pixel is within the source */
    int32_t xa = x0, xb = x1;
    if (dsx > 0) {
        xa = xa > sxp - sx0 ? xa : sxp - sx0;
        xb = xb < sxp - sx0 + sw ? xb : sxp - sx0 + sw;
    } else {
        xa = xa > sxp + sx0 - sw + 1 ? xa : sxp + sx0 - sw + 1;
        xb = xb < sxp + sx0 + 1 ? xb : sxp + sx0 + 1;
    }
    for (int32_t y = y0; y < y1; y++) {
        const int32_t sy = sy0 + dsy * (y - syp);
        if (sy < 0 || sy >= sh)
            continue;
        const uint16_t *srow = src + (size_t)sy * (size_t)sw;
        for (int j = 0; j < 2; j++) {
            const size_t ty = 2 * (size_t)y + (size_t)j;
            uint32_t *rr = t->rgb + ty * hp;
            const uint8_t *oo = g_old + (ty - 2 * (size_t)y0) * aw - 2 * (size_t)x0;
            const size_t at = (2 * (size_t)sy + (size_t)(dsy > 0 ? j : 1 - j)) * rw; /* the row at 2x */
            const uint32_t *ar = rgba ? rgba + at : NULL;
            const uint8_t *sr = shade ? shade + at : NULL;
            int32_t sx = sx0 + dsx * (xa - sxp);
            for (int32_t x = xa; x < xb; x++, sx += dsx) {
                const uint32_t kind = srow[sx] >> 8;
                if (!kind && !ar && !sr)
                    continue;
                const size_t p = 2 * (size_t)x, l = 2 * (size_t)sx + (size_t)il, r = 2 * (size_t)sx + (size_t)ir;
                const uint32_t a0 = ar ? ar[l] : 0, a1 = ar ? ar[r] : 0;
                if ((a0 & a1) >> 24 == 255) {
                    rr[p] = a0, rr[p + 1] = a1; /* opaque, the common case */
                    continue;
                }
                const uint32_t whole = kind == 1 ? 255 : 0; /* an effect merge's: unsmoothed */
                rr[p] = sprite_px(rr[p], a0, ar != NULL, kind, sr ? sr[l] : whole, keep, oo[p]);
                rr[p + 1] = sprite_px(rr[p + 1], a1, ar != NULL, kind, sr ? sr[r] : whole, keep, oo[p + 1]);
            }
        }
    }
}

#define TILE_W 64
#define TILE_H 32

void plat_hd_tile(const void *bits, const PlatHdTile *s)
{
    Twin *t = twin_of(bits);
    if (!t || !s->src || !s->old)
        return;
    if (!t->rgb && s->rgba && !(t->rgb = calloc((size_t)t->pitch * 4, (size_t)t->h * 4)))
        return;
    const size_t hp = 2 * (size_t)t->pitch;
    const int32_t bx0 = s->bx < 0 ? 0 : s->bx, by0 = s->by < 0 ? 0 : s->by;
    const int32_t bx1 = s->bx + (int32_t)s->bw > (int32_t)t->w ? (int32_t)t->w : s->bx + (int32_t)s->bw;
    const int32_t by1 = s->by + (int32_t)s->bh > (int32_t)t->h ? (int32_t)t->h : s->by + (int32_t)s->bh;
    for (int32_t y = by0; y < by1; y++) {
        const int32_t v = y - s->oy, vc = v < 0 ? 0 : v >= TILE_H ? TILE_H - 1 : v;
        /* the tile's row v (or the nearest) spans lo..hi in the picture */
        const int32_t n = vc < 15 ? 4 * vc + 2 : vc < 17 ? 64 : 4 * (31 - vc) + 2;
        const int32_t lo = s->ox + (TILE_W - n) / 2, hi = lo + n - 1;
        /* the pixels in the diamond and asked for: from a to b (end excluded) */
        int32_t a = 0, b = 0;
        if (v == vc && y >= s->y0 && y < s->y1) {
            a = lo > s->x0 ? lo : s->x0, b = hi + 1 < s->x1 ? hi + 1 : s->x1;
            a = a < bx0 ? bx0 : a, b = b > bx1 ? bx1 : b;
        }
        const uint8_t *row = t->bits + (size_t)y * (size_t)t->pitch;
        const uint8_t *old = s->old + (size_t)(y - s->by) * s->bw - s->bx;
        const uint16_t *src = s->src + (size_t)vc * TILE_W - s->ox;
        const uint8_t *pix = s->pix ? s->pix + (size_t)vc * TILE_W - s->ox : NULL;
        uint8_t *h0 = t->hd + (size_t)(2 * y) * hp, *h1 = h0 + hp;
        uint32_t *r0 = t->rgb ? t->rgb + (size_t)(2 * y) * hp : NULL, *r1 = r0 ? r0 + hp : NULL;
        const uint32_t *p0 = s->rgba ? s->rgba + (size_t)(2 * vc) * (2 * TILE_W) - 2 * (ptrdiff_t)s->ox : NULL;
        const uint32_t *p1 = p0 ? p0 + 2 * TILE_W : NULL;
        const int32_t sa = a < b ? a : bx1; /* where the span starts (none: the end) */
        int32_t x = bx0;
        if (x < sa && memcmp(row + x, old + x, (size_t)(sa - x)) == 0)
            x = sa; /* nothing changed before the span */
        for (; x < bx1; x++) {
            if (x == a && a < b) { /* the span in the diamond and asked for: each pixel taken */
                if (r0 && p0 && s->pix && memcmp(row + a, pix + a, (size_t)(b - a)) == 0) {
                    /* all of it shows the tile, as nearly always: at once */
                    for (; x < b; x++)
                        h0[2 * x] = h0[2 * x + 1] = h1[2 * x] = h1[2 * x + 1] = row[x];
                    memcpy(r0 + 2 * a, p0 + 2 * (ptrdiff_t)a, 8 * (size_t)(b - a));
                    memcpy(r1 + 2 * a, p1 + 2 * (ptrdiff_t)a, 8 * (size_t)(b - a));
                }
                for (; x < b; x++) {
                    const uint8_t c = row[x];
                    h0[2 * x] = h0[2 * x + 1] = h1[2 * x] = h1[2 * x + 1] = c;
                    if (!r0)
                        continue;
                    if ((src[x] & 255) == c) { /* it shows the tile */
                        if (p0)
                            memcpy(r0 + 2 * x, p0 + 2 * (ptrdiff_t)x, 8), memcpy(r1 + 2 * x, p1 + 2 * (ptrdiff_t)x, 8);
                        else
                            r0[2 * x] = r0[2 * x + 1] = r1[2 * x] = r1[2 * x + 1] = 0;
                    } else if (c != old[x]) /* else the blitter left it as it was: its colours stay */
                        r0[2 * x] = r0[2 * x + 1] = r1[2 * x] = r1[2 * x + 1] = 0;
                }
                if (x >= bx1 || memcmp(row + x, old + x, (size_t)(bx1 - x)) == 0)
                    break; /* nothing changed after it */
            }
            /* elsewhere what changed: past the clip in the diamond, or past it */
            const uint8_t c = row[x];
            if (c == old[x])
                continue;
            h0[2 * x] = h0[2 * x + 1] = h1[2 * x] = h1[2 * x + 1] = c;
            if (!r0)
                continue;
            const int in = v == vc && x >= lo && x <= hi;
            int32_t su = -1;
            if (in && (src[x] & 255) == c)
                su = x;
            else if (!in) /* the row's nearest */
                su = x < lo ? lo : x > hi ? hi : x;
            if (su < 0 || !p0) {
                r0[2 * x] = r0[2 * x + 1] = r1[2 * x] = r1[2 * x + 1] = 0;
                continue;
            }
            memcpy(r0 + 2 * x, p0 + 2 * (ptrdiff_t)su, 8), memcpy(r1 + 2 * x, p1 + 2 * (ptrdiff_t)su, 8);
        }
    }
}

static uint64_t *g_pack_keys; /* the pack's file names, sorted */
static size_t g_pack_n;

static int key_cmp(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

static SDL_EnumerationResult SDLCALL pack_entry(void *ud, const char *dir, const char *name)
{
    (void)ud, (void)dir;
    static size_t cap;
    char hex[17];
    if (SDL_strlen(name) != 20 || SDL_strcasecmp(name + 16, ".png") != 0)
        return SDL_ENUM_CONTINUE;
    SDL_memcpy(hex, name, 16);
    hex[16] = 0;
    char *end;
    uint64_t k = SDL_strtoull(hex, &end, 16);
    if (*end)
        return SDL_ENUM_CONTINUE;
    if (g_pack_n == cap) {
        size_t c = cap ? 2 * cap : 256;
        uint64_t *p = realloc(g_pack_keys, c * sizeof *p);
        if (!p)
            return SDL_ENUM_FAILURE;
        g_pack_keys = p, cap = c;
    }
    g_pack_keys[g_pack_n++] = k;
    return SDL_ENUM_CONTINUE;
}

/* the names in the pack: how many */
static size_t packs_init(void)
{
    if (g_export_dir[0])
        SDL_CreateDirectory(g_export_dir);
    if (g_pack_dir[0]) {
        SDL_EnumerateDirectory(g_pack_dir, pack_entry, NULL);
        if (g_pack_n)
            qsort(g_pack_keys, g_pack_n, sizeof *g_pack_keys, key_cmp);
        fprintf(stderr, "hd: pack %s: %zu sprites\n", g_pack_dir, g_pack_n);
    }
    return g_pack_n;
}

/* Exports wait for a settled palette: a sprite is first drawn while the screen fades in,
 * and its colours would be the fade's. Written once the palette has stayed the same for
 * EXPORT_SETTLE frames and isn't dark. */
#define EXPORT_SETTLE 30
typedef struct Export {
    uint64_t key;
    uint32_t w, h;
    uint16_t *src; /* a copy */
} Export;
static Export *g_exports;
static size_t g_export_n, g_export_cap;
static int g_settled; /* frames the palette (g_lut) has stayed the same */

static int palette_settled(void)
{
    if (g_settled < EXPORT_SETTLE)
        return 0;
    uint64_t sum = 0;
    for (int i = 0; i < 256; i++)
        sum += (g_lut[i] >> 16 & 255) + (g_lut[i] >> 8 & 255) + (g_lut[i] & 255);
    return sum >= 256 * 3 * 16; /* not dark: a fade held */
}

static void export_write(const Export *e, const uint32_t *lut);

void plat_hd_export(uint64_t key, uint32_t w, uint32_t h, const uint16_t *src)
{
    if (!g_export_dir[0] || !src)
        return;
    if (palette_settled()) {
        const Export e = {key, w, h, (uint16_t *)src};
        export_write(&e, g_lut);
        return;
    }
    for (size_t i = 0; i < g_export_n; i++)
        if (g_exports[i].key == key)
            return;
    if (g_export_n == g_export_cap) {
        size_t c = g_export_cap ? 2 * g_export_cap : 64;
        Export *p = realloc(g_exports, c * sizeof *p);
        if (!p)
            return;
        g_exports = p, g_export_cap = c;
    }
    uint16_t *copy = malloc((size_t)w * h * 2);
    if (!copy)
        return;
    memcpy(copy, src, (size_t)w * h * 2);
    g_exports[g_export_n++] = (Export){key, w, h, copy};
}

static void export_write(const Export *e, const uint32_t *lut)
{
    char fn[1300];
    SDL_snprintf(fn, sizeof fn, "%s/%016llx.png", g_export_dir, (unsigned long long)e->key);
    if (SDL_GetPathInfo(fn, NULL))
        return;
    SDL_Surface *sf = SDL_CreateSurface((int)e->w, (int)e->h, SDL_PIXELFORMAT_ARGB8888);
    if (!sf)
        return;
    for (uint32_t y = 0; y < e->h; y++) {
        uint32_t *d = (uint32_t *)((uint8_t *)sf->pixels + (size_t)y * (size_t)sf->pitch);
        for (uint32_t x = 0; x < e->w; x++) {
            const uint16_t v = e->src[(size_t)y * e->w + x];
            d[x] = v >> 8 == 3 ? 0xff000000 | lut[v & 255] : v >> 8 == 1 ? 0x80000000 : 0;
        }
    }
    SDL_SavePNG(sf, fn);
    SDL_DestroySurface(sf);
}

/* the frame's palette, as it is without a fade */
static void exports_frame(const uint32_t *lut)
{
    if (memcmp(g_lut, lut, sizeof g_lut) != 0) {
        memcpy(g_lut, lut, sizeof g_lut);
        g_lut_gen++;
        g_settled = 0;
        return;
    }
    if (g_settled < EXPORT_SETTLE)
        g_settled++;
    if (!g_export_n || !palette_settled())
        return;
    for (size_t i = 0; i < g_export_n; i++) {
        export_write(&g_exports[i], g_lut);
        free(g_exports[i].src);
    }
    g_export_n = 0;
}

/* The engine fades a screen by its palette (display.c, SpriteFadePalette). The colour layer
 * keeps full colours and is faded when shown: while the frame's palette is the faded one
 * announced here, by its step / steps. */
static uint32_t g_full[256], g_faded[256], g_fade_step, g_fade_steps;

static uint8_t faded(uint32_t v, uint32_t step, uint32_t steps)
{
    return (uint8_t)((step * v + steps / 2) / steps); /* as palette_fade (blit.c) */
}

void plat_hd_fade(const PlatColor *full, uint32_t step, uint32_t steps)
{
    if (!plat_hd_packs_on() || !steps)
        return;
    for (int i = 0; i < 256; i++) {
        const uint8_t *c = (const uint8_t *)&full[i]; /* r, g, b, flags */
        g_full[i] = (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
        g_faded[i] = (uint32_t)faded(c[0], step, steps) << 16 | (uint32_t)faded(c[1], step, steps) << 8 |
                     faded(c[2], step, steps);
    }
    g_fade_step = step, g_fade_steps = steps;
}

/* c as the fade shows it */
static uint32_t fade_px(uint32_t c)
{
    return (uint32_t)faded(c >> 16 & 255, g_fade_step, g_fade_steps) << 16 |
           (uint32_t)faded(c >> 8 & 255, g_fade_step, g_fade_steps) << 8 | faded(c & 255, g_fade_step, g_fade_steps);
}

/* each frame, with its palette: g_lut takes it; 1 while it is faded */
static int palette_frame(const uint32_t *lut)
{
    int fading = g_fade_steps && g_fade_step < g_fade_steps;
    for (int i = 0; i < 256 && fading; i++)
        fading = (lut[i] & 0xffffff) == g_faded[i];
    exports_frame(fading ? g_full : lut);
    return fading;
}

const uint32_t *plat_hd_pack(uint64_t key, uint32_t w, uint32_t h)
{
    if (!g_pack_n || !bsearch(&key, g_pack_keys, g_pack_n, sizeof key, key_cmp))
        return NULL;
    char fn[1300];
    SDL_snprintf(fn, sizeof fn, "%s/%016llx.png", g_pack_dir, (unsigned long long)key);
    SDL_Surface *sf = SDL_LoadPNG(fn);
    if (!sf)
        return NULL;
    SDL_Surface *c = SDL_ConvertSurface(sf, SDL_PIXELFORMAT_ARGB8888);
    SDL_DestroySurface(sf);
    if (!c)
        return NULL;
    uint32_t *px = NULL;
    if ((uint32_t)c->w != 2 * w || (uint32_t)c->h != 2 * h) {
        fprintf(stderr, "hd: %s is %dx%d, not %ux%u: not used\n", fn, c->w, c->h, 2 * w, 2 * h);
    } else if ((px = malloc((size_t)c->w * (size_t)c->h * 4)) != NULL) {
        for (int y = 0; y < c->h; y++)
            memcpy(px + (size_t)y * (size_t)c->w, (uint8_t *)c->pixels + (size_t)y * (size_t)c->pitch, (size_t)c->w * 4);
    }
    SDL_DestroySurface(c);
    return px;
}

/* ---- the frame ---- */

static uint32_t *g_hd_frame;
static size_t g_hd_frame_size;
static uint64_t g_frames, g_repaired, g_pixels;

/* The shown frame at 2x from the front's twin: `frame` is the 8-bit picture as shown (w x h,
 * after the palette, the borders and the overlay), `bits` the front's indices, `lut` its
 * palette. A pixel the twin disagrees with, or that the picture changed after the palette,
 * comes from `frame`, doubled; the twin is mended to match. NULL: no twin. */
const uint32_t *hd_compose(const uint32_t *frame, const uint8_t *bits, int32_t pitch, uint32_t w, uint32_t h,
                           const uint32_t *lut)
{
    Twin *t = NULL;
    for (int i = 0; i < g_twin_n; i++)
        if (g_twins[i].bits == bits && g_twins[i].w == w && g_twins[i].h == h)
            t = &g_twins[i];
    if (!t || !lut)
        return NULL;
    if ((size_t)w * h * 4 > g_hd_frame_size) {
        uint32_t *p = realloc(g_hd_frame, (size_t)w * h * 16);
        if (!p)
            return NULL;
        g_hd_frame = p;
        g_hd_frame_size = (size_t)w * h * 4;
    }
    const int fading = palette_frame(lut);
    uint64_t repaired = 0;
    uint32_t bx0 = w, by0 = h, bx1 = 0, by1 = 0; /* the repaired pixels' bounds */
    const size_t hp = 2 * (size_t)t->pitch, fw = 2 * (size_t)w;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *s = bits + (size_t)y * (size_t)pitch;
        const uint32_t *f = frame + (size_t)y * w;
        uint8_t *h0 = t->hd + 2 * (size_t)y * hp, *h1 = h0 + hp;
        uint32_t *d0 = g_hd_frame + 2 * (size_t)y * fw, *d1 = d0 + fw;
        for (uint32_t x = 0; x < w; x++) {
            const uint8_t c = s[x];
            if (h0[2 * x] != c) { /* written by something not replayed */
                h0[2 * x] = h0[2 * x + 1] = h1[2 * x] = h1[2 * x + 1] = c;
                rgb_clear(t, x, y, 1, 1);
                repaired++;
                bx0 = x < bx0 ? x : bx0, bx1 = x > bx1 ? x : bx1, by0 = y < by0 ? y : by0, by1 = y;
            }
            if (f[x] != lut[c]) { /* the borders or the overlay */
                d0[2 * x] = d0[2 * x + 1] = d1[2 * x] = d1[2 * x + 1] = f[x];
                continue;
            }
            d0[2 * x] = lut[h0[2 * x]], d0[2 * x + 1] = lut[h0[2 * x + 1]];
            d1[2 * x] = lut[h1[2 * x]], d1[2 * x + 1] = lut[h1[2 * x + 1]];
            if (t->rgb) { /* a replacement's colours */
                const uint32_t *r0 = t->rgb + 2 * (size_t)y * hp + 2 * (size_t)x, *r1 = r0 + hp;
                if (r0[0] >> 24)
                    d0[2 * x] = fading ? fade_px(r0[0]) : r0[0] & 0xffffff;
                if (r0[1] >> 24)
                    d0[2 * x + 1] = fading ? fade_px(r0[1]) : r0[1] & 0xffffff;
                if (r1[0] >> 24)
                    d1[2 * x] = fading ? fade_px(r1[0]) : r1[0] & 0xffffff;
                if (r1[1] >> 24)
                    d1[2 * x + 1] = fading ? fade_px(r1[1]) : r1[1] & 0xffffff;
            }
        }
    }
    g_frames++, g_repaired += repaired, g_pixels += (uint64_t)w * h;
    static int stats = -1;
    if (stats < 0)
        stats = SDL_getenv("DOMINION_HD_STATS") ? SDL_atoi(SDL_getenv("DOMINION_HD_STATS")) : 0;
    if (stats > 1 && repaired)
        fprintf(stderr, "hd: frame %llu: %llu repaired in %u,%u-%u,%u\n", (unsigned long long)g_frames,
                (unsigned long long)repaired, bx0, by0, bx1, by1);
    if (stats && g_frames % 100 == 0) {
        fprintf(stderr, "hd: %llu frames, %.4f%% of pixels repaired (last frame %llu)\n", (unsigned long long)g_frames,
                g_pixels ? 100.0 * (double)g_repaired / (double)g_pixels : 0.0, (unsigned long long)repaired);
        g_repaired = g_pixels = 0;
    }
    return g_hd_frame;
}

