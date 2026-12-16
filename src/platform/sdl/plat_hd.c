/* (ours) The HD renderer's twins (docs/PHASE3_PLAN.md, step 2): for each 8-bit picture the
 * engine draws into (a DirectDraw surface's memory, or a bitmap such as the terrain), a twin
 * at twice the size. A twin belongs to the memory block, not to the surface: a flip rotates
 * the blocks along the chain, and each block's twin goes with it.
 *
 * The twin holds palette indices, 2x2 per pixel of the block (milestone 1). Whatever draws
 * into a block can replay its drawing into the twin (plat_hd_written: the area doubled);
 * what doesn't is found when the frame is shown: a pixel whose 8-bit value differs from its
 * twin's top left was written by something not replayed, and is taken from the 8-bit
 * picture (plat_display.c, compose). Off unless $DOMINION_HD is set.
 *
 * Milestone 3, true colour: a twin can also have a colour layer, a 0xffrrggbb per pixel of
 * the twin, where a pack's replacement sprite was drawn (top byte 0: none, the palette's
 * colour of the index is shown). Every write to the twin's indices clears it, except a
 * shadow, which darkens it as the palette's shadow darkened the index. */
#include "sdl_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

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

int plat_hd_on(void)
{
    static int on = -1;
    if (on < 0)
        on = SDL_getenv("DOMINION_HD") != NULL;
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

static uint32_t g_lut[256]; /* the palette, as the last frame showed it */
static uint8_t *g_old;      /* a sprite's area before its replay */
static size_t g_old_size;

int plat_hd_packs_on(void)
{
    static int on = -1;
    if (on < 0)
        on = plat_hd_on() && (SDL_getenv("DOMINION_HD_PACK") || SDL_getenv("DOMINION_HD_EXPORT"));
    return on;
}

static uint32_t channel_ratio(uint32_t c, uint32_t num, uint32_t den, int sh)
{
    uint32_t v = c >> sh & 255, n = num >> sh & 255, d = den >> sh & 255;
    v = d ? v * n / d : n;
    return (v > 255 ? 255 : v) << sh;
}

/* c scaled per channel by num / den (palette colours): a shadow, a team colour */
static uint32_t ratio(uint32_t c, uint32_t num, uint32_t den)
{
    return channel_ratio(c, num, den, 16) | channel_ratio(c, num, den, 8) | channel_ratio(c, num, den, 0);
}

static uint32_t blend(uint32_t a, uint32_t under)
{
    uint32_t al = a >> 24, r = 0;
    if (al == 255)
        return a & 0xffffff;
    for (int sh = 0; sh <= 16; sh += 8)
        r |= (((a >> sh & 255) * al + (under >> sh & 255) * (255 - al) + 127) / 255) << sh;
    return r;
}

void plat_hd_sprite(const void *bits, const PlatHdSprite *s, int phase)
{
    Twin *t = NULL;
    for (int i = 0; i < g_twin_n; i++)
        if (g_twins[i].bits == bits)
            t = &g_twins[i];
    if (!t || !s->src)
        return;
    /* the area within the picture */
    int32_t x0 = s->x < 0 ? 0 : s->x, y0 = s->y < 0 ? 0 : s->y;
    int32_t x1 = s->x + (int32_t)s->w, y1 = s->y + (int32_t)s->h;
    x1 = x1 > (int32_t)t->w ? (int32_t)t->w : x1, y1 = y1 > (int32_t)t->h ? (int32_t)t->h : y1;
    if (x0 >= x1 || y0 >= y1)
        return;
    const size_t hp = 2 * (size_t)t->pitch, aw = 2 * (size_t)(x1 - x0);
    if (phase == 0) { /* the indices under it, for its shadows */
        if (!t->rgb)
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
        return;
    }
        return;
    const int have_old = t->rgb != NULL;
    if (!t->rgb && !(t->rgb = calloc((size_t)t->pitch * 4, (size_t)t->h * 4)))
        return;
    for (int32_t y = y0; y < y1; y++) {
        const int32_t sy = s->sy0 + s->dsy * (y - s->y);
        if (sy < 0 || sy >= (int32_t)s->src_h)
            continue;
        for (int32_t x = x0; x < x1; x++) {
            const int32_t sx = s->sx0 + s->dsx * (x - s->x);
            if (sx < 0 || sx >= (int32_t)s->src_w)
                continue;
            const uint16_t v = s->src[(size_t)sy * s->src_w + (size_t)sx];
            const uint32_t kind = v >> 8, idx = v & 255;
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    const size_t p = (size_t)(2 * y + j) * hp + 2 * (size_t)x + (size_t)i;
                    uint32_t a = 0;
                    if (s->rgba && !s->effect && kind != 1) {
                        const size_t ry = 2 * (size_t)sy + (size_t)(s->dsy > 0 ? j : 1 - j);
                        const size_t rx = 2 * (size_t)sx + (size_t)(s->dsx > 0 ? i : 1 - i);
                        a = s->rgba[ry * 2 * s->src_w + rx];
                    }
                    if (a >> 24) {
                        if (kind == 3 && s->cmap && (s->cmap[idx] & 255) != idx) /* a team colour */
                            a = (a & 0xff000000) | ratio(a, g_lut[s->cmap[idx] & 255], g_lut[idx]);
                        const uint32_t under = t->rgb[p] >> 24 ? t->rgb[p] : g_lut[t->hd[p]];
                        t->rgb[p] = 0xff000000 | blend(a, under);
                    } else if (kind == 3) {
                        t->rgb[p] = 0;
                    } else if (kind == 1 && have_old && t->rgb[p] >> 24) {
                        const uint8_t old = g_old[(size_t)(2 * y + j - 2 * y0) * aw + (size_t)(2 * x + i - 2 * x0)];
                        if (old != t->hd[p])
                            t->rgb[p] = 0xff000000 | ratio(t->rgb[p], g_lut[t->hd[p]], g_lut[old]);
                    }
                }
        }
    }
}

static char g_pack_dir[1024], g_export_dir[1024];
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

static void packs_init(void)
{
    static int done;
    if (done)
        return;
    done = 1;
    const char *p = SDL_getenv("DOMINION_HD_PACK"), *e = SDL_getenv("DOMINION_HD_EXPORT");
    if (e) {
        SDL_snprintf(g_export_dir, sizeof g_export_dir, "%s", e);
        SDL_CreateDirectory(g_export_dir);
    }
    if (p) {
        SDL_snprintf(g_pack_dir, sizeof g_pack_dir, "%s", p);
        SDL_EnumerateDirectory(g_pack_dir, pack_entry, NULL);
        if (g_pack_n)
            qsort(g_pack_keys, g_pack_n, sizeof *g_pack_keys, key_cmp);
        fprintf(stderr, "hd: pack %s: %zu sprites\n", g_pack_dir, g_pack_n);
    }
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
    packs_init();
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
    char fn[1100];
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

/* each frame, with its palette: g_lut takes it */
static void exports_frame(const uint32_t *lut)
{
    if (memcmp(g_lut, lut, sizeof g_lut) != 0) {
        memcpy(g_lut, lut, sizeof g_lut);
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

const uint32_t *plat_hd_pack(uint64_t key, uint32_t w, uint32_t h)
{
    packs_init();
    if (!g_pack_n || !bsearch(&key, g_pack_keys, g_pack_n, sizeof key, key_cmp))
        return NULL;
    char fn[1100];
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
    exports_frame(lut);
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
                    d0[2 * x] = r0[0] & 0xffffff;
                if (r0[1] >> 24)
                    d0[2 * x + 1] = r0[1] & 0xffffff;
                if (r1[0] >> 24)
                    d1[2 * x] = r1[0] & 0xffffff;
                if (r1[1] >> 24)
                    d1[2 * x + 1] = r1[1] & 0xffffff;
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

