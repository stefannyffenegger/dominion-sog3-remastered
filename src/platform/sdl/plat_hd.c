/* (ours) The HD renderer's twins (docs/PHASE3_PLAN.md, step 2): for each 8-bit picture the
 * engine draws into (a DirectDraw surface's memory, or a bitmap such as the terrain), a twin
 * at twice the size. A twin belongs to the memory block, not to the surface: a flip rotates
 * the blocks along the chain, and each block's twin goes with it.
 *
 * The twin holds palette indices, 2x2 per pixel of the block (milestone 1). Whatever draws
 * into a block can replay its drawing into the twin (plat_hd_written: the area doubled);
 * what doesn't is found when the frame is shown: a pixel whose 8-bit value differs from its
 * twin's top left was written by something not replayed, and is taken from the 8-bit
 * picture (plat_display.c, compose). Off unless $DOMINION_HD is set. */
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
} Twin;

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
    t->bits = bits, t->pitch = pitch, t->w = w, t->h = h, t->hd = hd;
    /* the block's picture so far, doubled */
    plat_hd_written(bits, pitch, w, h);
    return hd;
}

void plat_hd_unregister(const void *bits)
{
    for (int i = 0; i < g_twin_n; i++)
        if (g_twins[i].bits == bits) {
            free(g_twins[i].hd);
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
            if (d0[2 * k] != c)
                d0[2 * k] = d0[2 * k + 1] = d1[2 * k] = d1[2 * k + 1] = c;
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
                repaired++;
                bx0 = x < bx0 ? x : bx0, bx1 = x > bx1 ? x : bx1, by0 = y < by0 ? y : by0, by1 = y;
            }
            if (f[x] != lut[c]) { /* the borders or the overlay */
                d0[2 * x] = d0[2 * x + 1] = d1[2 * x] = d1[2 * x + 1] = f[x];
                continue;
            }
            d0[2 * x] = lut[h0[2 * x]], d0[2 * x + 1] = lut[h0[2 * x + 1]];
            d1[2 * x] = lut[h1[2 * x]], d1[2 * x + 1] = lut[h1[2 * x + 1]];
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

