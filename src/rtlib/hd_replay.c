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
 * as before (milestone 1).
 *
 * Packs (milestone 3): with $DOMINION_HD_PACK or $DOMINION_HD_EXPORT set, each sprite is
 * also decoded and named by a hash of its pixels; the export writes it as <name>.png, the
 * pack's <name>.png (twice its size) replaces it in the twin's colour layer
 * (plat_hd_sprite). */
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
    uint8_t *dib;        /* the doubled bitmap: header, then pixels */
    uint16_t *dec;       /* packs: its pixels decoded (PlatHdSprite.src) */
    const uint32_t *rgba; /* packs: its replacement */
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

/* the name of a sprite in packs: a hash of its size and coded rows */
static uint64_t sprite_key(const uint8_t *bits, size_t n, uint32_t w, uint32_t h)
{
    uint64_t k = 0xcbf29ce484222325ull;
    const uint32_t head[2] = {w, h};
    const uint8_t *hb = (const uint8_t *)head;
    for (size_t i = 0; i < sizeof head; i++)
        k = (k ^ hb[i]) * 0x100000001b3ull;
    for (size_t i = 0; i < n; i++)
        k = (k ^ bits[i]) * 0x100000001b3ull;
    return k;
}

/* the coded rows (bottom first) as kind << 8 | index, rows top down */
static uint16_t *decode(const uint8_t *s, uint32_t w, uint32_t h)
{
    uint16_t *out = plat_heap_alloc(w * h * 2, 1);
    if (!out)
        return NULL;
    for (uint32_t r = 0; r < h; r++) {
        uint16_t *row = out + (size_t)(h - 1 - r) * w;
        uint32_t nseg = s[0], x = 0;
        s += 2;
        for (; nseg; nseg--) {
            uint16_t v = *(const uint16_t *)s;
            s += 2;
            uint32_t type = v >> 11, len = v & 0x7ff;
            for (uint32_t i = 0; i < len; i++, x++)
                if (x < w)
                    row[x] = type == 3 ? (uint16_t)(0x300 | s[i]) : type == 1 ? 0x100 : 0;
            if (type == 3)
                s += (len + 1) & ~1u;
        }
    }
    return out;
}

/* the pack's side of a new cache entry */
static void packs_entry(Doubled *c)
{
    plat_heap_free(c->dec);
    c->dec = NULL, c->rgba = NULL;
    if (!plat_hd_packs_on())
        return;
    if (!(c->dec = decode(c->bits, c->w, c->h)))
        return;
    const uint64_t key = sprite_key(c->bits, rle_size(c->bits, c->h), c->w, c->h);
    plat_hd_export(key, c->w, c->h, c->dec);
    c->rgba = plat_hd_pack(key, c->w, c->h); /* kept for good, like the entry */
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

/* src's cache entry, doubled; NULL when it can't be */
static const Doubled *doubled(const uint8_t *src)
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
            return c->dib ? c : NULL;
        plat_heap_free(c->dib); /* the bitmap changed since: made again */
        c->dib = NULL;
        size_t n;
        if (!(c->dib = make_doubled(src, &n)))
            return NULL;
        c->bits = bits, c->w = w, c->h = h, c->flags = flags, c->sum = sum;
        packs_entry(c);
        return c;
    }
    if (g_cached >= CACHE_SIZE * 3 / 4)
        return NULL;
    Doubled *c = &g_cache[i];
    size_t n;
    if (!(c->dib = make_doubled(src, &n)))
        return NULL;
    c->src = src, c->bits = bits, c->w = w, c->h = h, c->flags = flags, c->sum = sum;
    packs_entry(c);
    g_cached++;
    return c;
}

/* ---- the replays ---- */

/* the colour layer's view of a merge (plat_hd_sprite), as the merge places the source
 * (blit.c, dib_merge_rle): rows bottom first, drawn upwards into a top-down picture unless
 * flipped vertically, which a bottom-up picture ignores; the picture's pixels, or NULL
 * when there's nothing for the colour layer to do */
static const void *sprite_area(PlatHdSprite *ps, const Doubled *c, const uint8_t *dst, int w, int h, int dx, int dy,
                               int sx, int sy, uint32_t flip, uint32_t cmap, int effect)
{
    if (!c->dec)
        return NULL;
    const int top_down = (F(uint8_t, dst, 0x10) & DIB_TOP_DOWN) != 0, vflip = (flip & 0xff00) != 0;
    memset(ps, 0, sizeof *ps);
    ps->x = dx, ps->w = (uint32_t)w, ps->h = (uint32_t)h;
    ps->src = c->dec, ps->src_w = c->w, ps->src_h = c->h;
    if (flip & 0xff)
        ps->sx0 = (int32_t)c->w - 1 - sx, ps->dsx = -1;
    else
        ps->sx0 = sx, ps->dsx = 1;
    if (top_down) {
        ps->y = dy;
        ps->sy0 = vflip ? sy + h - 1 : sy, ps->dsy = vflip ? -1 : 1;
    } else {
        ps->y = (int32_t)F(uint32_t, dst, 0xc) - dy - h;
        ps->sy0 = sy + h - 1, ps->dsy = -1;
    }
    ps->cmap = (const uint32_t *)(uintptr_t)cmap;
    ps->rgba = c->rgba;
    ps->effect = effect;
    return SP(const uint8_t *, dst, 0x20);
}

int hd_replay_merge(uint32_t dst, uint32_t src, int w, int h, int dx, int dy, int sx, int sy, uint32_t flip,
                    uint32_t cmap, const MergeEnv *e)
{
    uint8_t *hdr = g_hdr;
    if (!plat_hd_on() || !twin_header((const uint8_t *)(uintptr_t)dst, hdr))
        return 0;
    const Doubled *c = doubled((const uint8_t *)(uintptr_t)src);
    if (!c)
        return 0;
    PlatHdSprite ps;
    const void *bits = sprite_area(&ps, c, (const uint8_t *)(uintptr_t)dst, w, h, dx, dy, sx, sy, flip, cmap, 0);
    if (bits)
        plat_hd_sprite(bits, &ps, 0);
    dib_merge_rle(e, hdr, (void *)c->dib, 2 * (uint32_t)w, 2 * (uint32_t)h, 2 * dx, 2 * dy, 2 * (uint32_t)sx,
                  2 * (uint32_t)sy, flip, (const uint32_t *)(uintptr_t)cmap);
    if (bits)
        plat_hd_sprite(bits, &ps, 1);
    return 1;
}

int hd_replay_fx_merge(uint32_t dst, uint32_t src, int w, int h, int dx, int dy, int sx, int sy, uint32_t flip,
                       uint32_t fx, uint32_t arg, uint32_t cmap, const FxEnv *e)
{
    uint8_t *hdr = g_hdr;
    if (!plat_hd_on() || !twin_header((const uint8_t *)(uintptr_t)dst, hdr))
        return 0;
    const Doubled *c = doubled((const uint8_t *)(uintptr_t)src);
    if (!c)
        return 0;
    PlatHdSprite ps;
    const void *bits = sprite_area(&ps, c, (const uint8_t *)(uintptr_t)dst, w, h, dx, dy, sx, sy, flip, cmap, 1);
    if (bits)
        plat_hd_sprite(bits, &ps, 0);
    dib_merge_fx_rle(e, hdr, (void *)c->dib, 2 * (uint32_t)w, 2 * (uint32_t)h, 2 * dx, 2 * dy, 2 * (uint32_t)sx,
                     2 * (uint32_t)sy, flip, fx, (int32_t)arg, (const uint32_t *)(uintptr_t)cmap);
    if (bits)
        plat_hd_sprite(bits, &ps, 1);
    return 1;
}

