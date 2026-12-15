/* (ours) The HD renderer's replay (docs/PHASE3_PLAN.md, step 2, milestone 2): a sprite merge
 * drawn into a bitmap that has a twin (platform.h, plat_hd_register) is drawn again into the
 * twin, by the same blitter, at twice the size: from a doubled copy of the source (made once
 * and kept), at doubled coordinates, with the same flip, colour map and effect. The twin
 * then holds what the 8-bit merge drew, doubled; the frame check (sdl/plat_hd.c) counts any
 * pixel where it doesn't.
 *
 * Run-length coded sources only (the sprites). The plain merge handles its effect pixels
 * (1 shadow, 2 highlight, 3 spot colour) in pairs, with quirks that a doubled source can't
 * repeat (a shadow pixel beside a transparent one may write the transparent one's 0), so a
 * plain source isn't replayed: its merge's area is taken from the 8-bit picture, doubled,
 * as before (milestone 1). */
#include "orig.h"
#include "blit.h"
#include "draw.h"
#include "hd_replay.h"
#include "platform.h"
#include <string.h>

#define F(type, p, off) (*(type *)((uint8_t *)(p) + PTR32_OFF(off)))
#define DIB_HEAD 0x24
#define DIB_RLE 0x80
#define DIB_TOP_DOWN 0x40

/* the header the replays draw into: static, so below 4 GB on 64-bit too, where the
 * blitters' 32-bit bitmap arguments reach (the stack isn't); drawing is single-threaded */
static uint8_t g_hdr[DIB_HEAD];

/* a header for the twin of dst's pixels, in `hdr` (DIB_HEAD bytes); 0: dst has no twin */
static int twin_header(const uint8_t *dst, uint8_t *hdr)
{
    const uint8_t *bits = SP(const uint8_t *, dst, 0x20);
    uint8_t *twin = bits ? plat_hd_twin(bits) : NULL;
    if (!twin)
        return 0;
    memset(hdr, 0, DIB_HEAD);
    F(uint32_t, hdr, 4) = 2 * F(uint32_t, dst, 4);
    F(uint32_t, hdr, 8) = 2 * F(uint32_t, dst, 8);
    F(uint32_t, hdr, 0xc) = 2 * F(uint32_t, dst, 0xc);
    F(uint8_t, hdr, 0x10) = F(uint8_t, dst, 0x10) & DIB_TOP_DOWN;
    SP_SET(uint8_t *, hdr, 0x20, twin);
    return 1;
}

/* ---- doubled sources ---- */

/* the coded rows' size in bytes: h rows of a 16-bit count, then 16-bit segments, a literal
 * one followed by its pixels padded to even */
static size_t rle_size(const uint8_t *p, uint32_t h)
{
    const uint8_t *s = p;
    for (uint32_t r = 0; r < h; r++) {
        uint32_t nseg = s[0];
        s += 2;
        for (; nseg; nseg--) {
            uint16_t v = *(const uint16_t *)s;
            s += 2;
            if (v >> 11 == 3)
                s += ((v & 0x7ff) + 1) & ~1u;
        }
    }
    return (size_t)(s - p);
}

/* one coded row doubled in width into out (room for it checked by the caller); the end */
static uint8_t *rle_row2(const uint8_t **ps, uint8_t *out)
{
    const uint8_t *s = *ps;
    uint32_t nseg = s[0];
    s += 2;
    uint8_t *count = out;
    out += 2;
    uint32_t n = 0;
    for (; nseg; nseg--) {
        uint16_t v = *(const uint16_t *)s;
        s += 2;
        uint32_t type = v >> 11, len = v & 0x7ff, left = 2 * len;
        const uint8_t *px = s;
        while (left) { /* at most 0x7ff a segment */
            uint32_t part = left > 0x7fe ? 0x7fe : left;
            *(uint16_t *)out = (uint16_t)(type << 11 | part);
            out += 2;
            n++;
            if (type == 3) {
                for (uint32_t i = 0; i < part / 2; i++)
                    out[2 * i] = out[2 * i + 1] = *px++;
                out += part; /* part is even */
            }
            left -= part;
        }
        if (type == 3)
            s += (len + 1) & ~1u;
    }
    *(uint16_t *)count = (uint16_t)n;
    *ps = s;
    return out;
}

typedef struct Doubled {
    const uint8_t *src, *bits; /* the source bitmap and its pixels, as they were */
    uint32_t w, h, flags, sum;
    uint8_t *dib; /* the doubled bitmap: header, then pixels */
} Doubled;

#define CACHE_SIZE 4096 /* open addressing; full: no more are made */
static Doubled g_cache[CACHE_SIZE];
static uint32_t g_cached;

/* a hash of the pixels: bitmaps such as a menu's animation or text change in place */
static uint32_t pixels_sum(const uint8_t *p, size_t n)
{
    uint64_t h = 0x9e3779b97f4a7c15ull ^ n;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t v;
        memcpy(&v, p + i, 8);
        h = (h ^ v) * 0x100000001b3ull;
        h ^= h >> 29;
    }
    for (; i < n; i++)
        h = (h ^ p[i]) * 0x100000001b3ull;
    return (uint32_t)(h ^ h >> 32);
}

static uint8_t *make_doubled(const uint8_t *src, size_t *size_out)
{
    const uint32_t w = F(uint32_t, src, 4), h = F(uint32_t, src, 0xc), flags = F(uint8_t, src, 0x10);
    const uint8_t *bits = SP(const uint8_t *, src, 0x20);
    uint8_t *dib;
    if (flags & DIB_RLE) {
        /* each row twice; a segment's length doubles (split at 0x7fe), its pixels too */
        const size_t in = rle_size(bits, h);
        size_t cap = DIB_HEAD + 4 * in + 8 * (size_t)h + 16;
        dib = plat_heap_alloc((uint32_t)cap, 0);
        if (!dib)
            return NULL;
        uint8_t *out = dib + DIB_HEAD;
        const uint8_t *s = bits;
        for (uint32_t r = 0; r < h; r++) {
            const uint8_t *row = s;
            out = rle_row2(&s, out);
            out = rle_row2(&row, out);
        }
        *size_out = (size_t)(out - dib);
    } else {
        const uint32_t stride = F(uint32_t, src, 8), stride2 = (2 * w + 3) & ~3u;
        dib = plat_heap_alloc((uint32_t)((size_t)DIB_HEAD + (size_t)stride2 * 2 * h), 1);
        if (!dib)
            return NULL;
        uint8_t *out = dib + DIB_HEAD;
        for (uint32_t r = 0; r < h; r++) {
            const uint8_t *s = bits + (size_t)r * stride;
            uint8_t *d0 = out + (size_t)(2 * r) * stride2, *d1 = d0 + stride2;
            for (uint32_t x = 0; x < w; x++)
                d0[2 * x] = d0[2 * x + 1] = d1[2 * x] = d1[2 * x + 1] = s[x];
        }
        F(uint32_t, dib, 8) = stride2;
        *size_out = DIB_HEAD + (size_t)stride2 * 2 * h;
    }
    memcpy(dib, src, 0x20);
    F(uint32_t, dib, 4) = 2 * w;
    if (flags & DIB_RLE)
        F(uint32_t, dib, 8) = 2 * F(uint32_t, src, 8);
    F(uint32_t, dib, 0xc) = 2 * h;
    SP_SET(uint8_t *, dib, 0x20, dib + DIB_HEAD);
    return dib;
}

/* src doubled; NULL when it can't be */
static const uint8_t *doubled(const uint8_t *src)
{
    const uint8_t *bits = SP(const uint8_t *, src, 0x20);
    if (!bits || !(F(uint8_t, src, 0x10) & DIB_RLE))
        return NULL;
    const uint32_t w = F(uint32_t, src, 4), h = F(uint32_t, src, 0xc), flags = F(uint8_t, src, 0x10);
    if (!w || !h || w > 0x1000 || h > 0x1000)
        return NULL;
    const uint32_t sum = pixels_sum(bits, (flags & DIB_RLE) ? rle_size(bits, h) : (size_t)F(uint32_t, src, 8) * h);
    uint32_t i = (uint32_t)(((uintptr_t)src >> 4) * 2654435761u) % CACHE_SIZE;
    for (uint32_t k = 0; k < CACHE_SIZE; k++, i = (i + 1) % CACHE_SIZE) {
        Doubled *c = &g_cache[i];
        if (!c->src)
            break;
        if (c->src != src)
            continue;
        if (c->bits == bits && c->w == w && c->h == h && c->flags == flags && c->sum == sum)
            return c->dib;
        plat_heap_free(c->dib); /* the bitmap changed since: made again */
        c->dib = NULL;
        size_t n;
        if (!(c->dib = make_doubled(src, &n)))
            return NULL;
        c->bits = bits, c->w = w, c->h = h, c->flags = flags, c->sum = sum;
        return c->dib;
    }
    if (g_cached >= CACHE_SIZE * 3 / 4)
        return NULL;
    Doubled *c = &g_cache[i];
    size_t n;
    if (!(c->dib = make_doubled(src, &n)))
        return NULL;
    c->src = src, c->bits = bits, c->w = w, c->h = h, c->flags = flags, c->sum = sum;
    g_cached++;
    return c->dib;
}

/* ---- the replays ---- */

int hd_replay_merge(uint32_t dst, uint32_t src, int w, int h, int dx, int dy, int sx, int sy, uint32_t flip,
                    uint32_t cmap, const MergeEnv *e)
{
    uint8_t *hdr = g_hdr;
    if (!plat_hd_on() || !twin_header((const uint8_t *)(uintptr_t)dst, hdr))
        return 0;
    const uint8_t *s2 = doubled((const uint8_t *)(uintptr_t)src);
    if (!s2)
        return 0;
    if (F(uint8_t, s2, 0x10) & DIB_RLE)
        dib_merge_rle(e, hdr, (void *)s2, 2 * (uint32_t)w, 2 * (uint32_t)h, 2 * dx, 2 * dy, 2 * (uint32_t)sx,
                      2 * (uint32_t)sy, flip, (const uint32_t *)(uintptr_t)cmap);
    else
        dib_merge_plain_cm(PTR32_VAL(hdr), PTR32_VAL(s2), 2 * w, 2 * h, 2 * dx, 2 * dy, 2 * sx,
                           2 * sy, flip, cmap);
    return 1;
}

int hd_replay_fx_merge(uint32_t dst, uint32_t src, int w, int h, int dx, int dy, int sx, int sy, uint32_t flip,
                       uint32_t fx, uint32_t arg, uint32_t cmap, const FxEnv *e)
{
    uint8_t *hdr = g_hdr;
    if (!plat_hd_on() || !twin_header((const uint8_t *)(uintptr_t)dst, hdr))
        return 0;
    const uint8_t *s2 = doubled((const uint8_t *)(uintptr_t)src);
    if (!s2)
        return 0;
    if (F(uint8_t, s2, 0x10) & DIB_RLE)
        dib_merge_fx_rle(e, hdr, (void *)s2, 2 * (uint32_t)w, 2 * (uint32_t)h, 2 * dx, 2 * dy, 2 * (uint32_t)sx,
                         2 * (uint32_t)sy, flip, fx, (int32_t)arg, (const uint32_t *)(uintptr_t)cmap);
    else
        dib_merge_plain_cm(PTR32_VAL(hdr), PTR32_VAL(s2), 2 * w, 2 * h, 2 * dx, 2 * dy, 2 * sx,
                           2 * sy, flip, 0);
    return 1;
}

