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
 * as before (milestone 1). With packs, the colour layer still takes it as a sprite
 * (plain_merge): what lies under its transparent pixels keeps its colours (the menus' and
 * panels' text is a layer of the whole menu's size), and packs can replace it.
 *
 * Packs (milestone 3): with an HD pack or $DOMINION_HD_EXPORT, each sprite is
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
    const uint8_t *shade; /* packs: its shadow at 2x */
    const uint8_t *light; /* packs: its light mask, made when first drawn as light */
} Doubled;

#define CACHE_SIZE 4096 /* open addressing; full: no more are made */
static Doubled g_cache[CACHE_SIZE];
static uint32_t g_cached;

/* a hash of the pixels: bitmaps such as a menu's animation or text change in place */
static uint32_t pixels_sum(const uint8_t *p, size_t n)
{
    /* four sums side by side: it runs for each sprite and tile drawn (__builtin_: the
     * modules' own memcpy goes byte by byte) */
    uint64_t q[4] = {0x9e3779b97f4a7c15ull ^ n, 1, 2, 3};
    size_t i = 0;
    for (; i + 32 <= n; i += 32) {
        uint64_t v[4];
        __builtin_memcpy(v, p + i, 32);
        for (int k = 0; k < 4; k++) {
            q[k] = (q[k] ^ v[k]) * 0x100000001b3ull;
            q[k] ^= q[k] >> 29;
        }
    }
    uint64_t h = 0;
    for (int k = 0; k < 4; k++) {
        h = (h ^ q[k]) * 0x100000001b3ull;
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
    if (c->dec)
        plat_hd_flush(); /* (queued sprites use it) */
    plat_heap_free(c->dec);
    c->dec = NULL, c->rgba = NULL, c->shade = NULL, c->light = NULL;
    if (!plat_hd_packs_on())
        return;
    if (!(c->dec = decode(c->bits, c->w, c->h)))
        return;
    const uint64_t key = sprite_key(c->bits, rle_size(c->bits, c->h), c->w, c->h);
    plat_hd_export(key, c->w, c->h, c->dec);
    c->rgba = plat_hd_pack(key, c->w, c->h); /* kept for good, like the entry */
    c->shade = plat_hd_shade(c->w, c->h, c->dec); /* (too) */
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
                               int sx, int sy, uint32_t flip, uint32_t cmap, const MergeEnv *e, int effect)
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
    ps->shade = c->shade;
    ps->shadow = e->dither_slow || e->dither_fast ? NULL : e->shadow;
    ps->effect = effect;
    return SP(const uint8_t *, dst, 0x20);
}

/* A merge asked for more rows than the sprite has (from its first, sy 0), unclipped: the
 * blitter's unclipped paths (blit.c) then decode rows past the sprite's end, from whatever
 * follows it, and place the real rows as many rows further on. The replay can't repeat what
 * follows (its doubled copy is elsewhere): it draws the real rows only, where the 8-bit
 * merge put them; what the rows past the end drew is taken from the 8-bit picture
 * (a later sync, the frame check). */
static void past_end(const uint8_t *src, const uint8_t *dst, int w, int *h, int *dy, int sx, int sy, uint32_t flip)
{
    const uint32_t sw1 = F(uint32_t, src, 4) - 1, rows = F(uint32_t, src, 0xc);
    if (sy || (uint32_t)*h <= rows)
        return;
    int hclip; /* as dib_merge_rle */
    if (!(flip & 0xff))
        hclip = !(sx == 0 && sw1 <= (uint32_t)(w + sx - 1));
    else {
        const uint32_t x0 = sw1 - (uint32_t)(w + sx - 1);
        hclip = !(x0 == 0 && sw1 <= sw1 - (uint32_t)sx);
    }
    if (hclip) /* the clipped path draws nothing then, the replay neither */
        return;
    if (!((F(uint8_t, dst, 0x10) & DIB_TOP_DOWN) && (flip & 0xff00))) /* drawn upwards: the real rows last */
        *dy += *h - (int)rows;
    *h = (int)rows;
}

/* ---- plain bitmaps (packs) ---- */

/* what a pack has for a plain bitmap, by its contents (text layers come and go, and change);
 * a slot is given up for the next bitmap that needs it */
typedef struct Plain {
    uint32_t sum, w, h;
    Doubled d; /* dec and rgba; both NULL: not replaced */
} Plain;
#define PLAIN_CACHE 1024
static Plain g_plain[PLAIN_CACHE];
static uint16_t *g_plain_px; /* the drawn part of one that isn't replaced */
static size_t g_plain_n;

/* a plain bitmap's pixel (blit.c, ptrans): 0 none, 1 shadow, the others drawn */
static inline uint16_t plain_px(uint8_t v) { return v > 1 ? (uint16_t)(0x300 | v) : (uint16_t)(v << 8); }

static const Plain *plain_entry(const uint8_t *bits, uint32_t w, uint32_t h, uint32_t pitch)
{
    const uint32_t sum = pixels_sum(bits, (size_t)pitch * h);
    Plain *p = &g_plain[(sum ^ w * 31 ^ h * 1009) % PLAIN_CACHE];
    if (p->sum == sum && p->w == w && p->h == h)
        return p;
    if (p->d.dec) {
        plat_hd_flush(); /* (queued sprites use it) */
        plat_heap_free(p->d.dec);
    }
    memset(p, 0, sizeof *p);
    p->sum = sum, p->w = w, p->h = h;
    /* its name: as a sprite's, over its pixels, bottom row first as stored */
    uint64_t k = 0xcbf29ce484222325ull;
    const uint32_t head[2] = {w, h};
    for (size_t i = 0; i < sizeof head; i++)
        k = (k ^ ((const uint8_t *)head)[i]) * 0x100000001b3ull;
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++)
            k = (k ^ bits[(size_t)y * pitch + x]) * 0x100000001b3ull;
    const uint32_t *rgba = plat_hd_pack(k, w, h);
    if (!rgba || !(p->d.dec = plat_heap_alloc(w * h * 2, 0)))
        return p;
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++)
            p->d.dec[(size_t)(h - 1 - y) * w + x] = plain_px(bits[(size_t)y * pitch + x]);
    p->d.w = w, p->d.h = h, p->d.rgba = rgba;
    return p;
}

/* ---- text layers (packs) ----
 * Text is put together off the screen: the letters, sprites, are merged into a plain bitmap,
 * which is recoloured, given a shadow (bmpfont.c), partly cleared, and then merged into the
 * picture. Such a bitmap gets a layer at 2x: a sprite merged into it puts its replacement
 * there, and the index each pixel has then is kept. What changes a pixel afterwards shows
 * as another index: a letter's pixel recoloured keeps its replacement's outline and takes the
 * new colour, one cleared goes, and one that something else drew shows as the original. */
typedef struct Text {
    const uint8_t *bits; /* the bitmap's pixels (bottom row first); NULL: free */
    uint32_t w, h, pitch;
    uint8_t *was;  /* w x h, rows top down: the index each pixel had */
    uint8_t *now;  /* ... has (scratch) */
    uint8_t *flat; /* ... its colour is that of this index, only its outline the layer's; 0: not so */
    uint16_t *dec; /* the bitmap as a sprite's source */
    uint32_t *px;  /* 0xaarrggbb, 2w x 2h, then at 1x */
    const uint8_t *shade;
    uint32_t lut_gen, used;
    int dirty;  /* dec, shade and the copy at 1x are to be made */
    int queued; /* work that uses it may be queued */
} Text;
#define TEXTS 48
#define TEXT_BYTES (64u << 20)
static Text g_text[TEXTS];
static uint32_t g_text_clock;
static size_t g_text_bytes;

static size_t text_size(uint32_t w, uint32_t h) { return (size_t)w * h * 25; }

static void text_idle(Text *t)
{
    if (t->queued)
        plat_hd_flush();
    t->queued = 0;
}

static void text_free(Text *t)
{
    if (!t->bits)
        return;
    text_idle(t);
    plat_heap_free(t->px); /* (the others are in the same block) */
    plat_hd_free(t->shade);
    g_text_bytes -= text_size(t->w, t->h);
    memset(t, 0, sizeof *t);
}

static Text *text_find(const uint8_t *bits, uint32_t w, uint32_t h, uint32_t pitch)
{
    for (int i = 0; i < TEXTS; i++)
        if (g_text[i].bits == bits) {
            if (g_text[i].w == w && g_text[i].h == h && g_text[i].pitch == pitch)
                return &g_text[i];
            text_free(&g_text[i]); /* another bitmap in its place */
        }
    return NULL;
}

static Text *text_new(const uint8_t *bits, uint32_t w, uint32_t h, uint32_t pitch)
{
    const size_t n = (size_t)w * h, size = text_size(w, h);
    if (size > TEXT_BYTES)
        return NULL;
    Text *t;
    for (;;) { /* a free place, or that of the one not used for longest */
        t = NULL;
        Text *old = NULL;
        for (int i = 0; i < TEXTS; i++) {
            if (!g_text[i].bits)
                t = &g_text[i];
            else if (!old || (int32_t)(g_text[i].used - old->used) < 0)
                old = &g_text[i];
        }
        if (t && g_text_bytes + size <= TEXT_BYTES)
            break;
        text_free(old);
    }
    if (!(t->px = plat_heap_alloc((uint32_t)size, 1)))
        return NULL;
    t->dec = (uint16_t *)(t->px + 5 * n);
    t->was = (uint8_t *)(t->dec + n), t->now = t->was + n, t->flat = t->now + n;
    t->bits = bits, t->w = w, t->h = h, t->pitch = pitch, t->dirty = 1;
    g_text_bytes += size;
    return t;
}

static inline void text_colour(Text *t, uint32_t x, uint32_t y, uint32_t c)
{
    uint32_t *q = t->px + (size_t)(2 * y) * (2 * t->w) + 2 * x;
    for (int i = 0; i < 4; i++) {
        uint32_t *p = q + (i & 1) + (i >> 1) * (size_t)(2 * t->w);
        *p = (*p & 0xff000000) | (c & 0xffffff);
    }
}

static inline void text_fill(Text *t, uint32_t x, uint32_t y, uint32_t argb)
{
    uint32_t *q = t->px + (size_t)(2 * y) * (2 * t->w) + 2 * x;
    q[0] = q[1] = q[2 * t->w] = q[2 * t->w + 1] = argb;
}

/* The layer follows what was done to the bitmap since; the `gw` x `gh` pixels at gx, gy that
 * `glyph` (kind << 8 | index) drew just now count as cleared. */
static void text_follow(Text *t, const uint16_t *glyph, uint32_t gx, uint32_t gy, uint32_t gw, uint32_t gh)
{
    uint32_t gen;
    const uint32_t *lut = plat_hd_palette(&gen);
    const uint32_t w = t->w, h = t->h;
    uint32_t y0 = h, y1 = 0; /* the rows that changed */
    for (uint32_t y = 0; y < h; y++) {
        uint8_t *now = t->now + (size_t)y * w;
        __builtin_memcpy(now, t->bits + (size_t)(h - 1 - y) * t->pitch, w);
        if (glyph && y - gy < gh)
            for (uint32_t x = 0; x < gw; x++)
                if (glyph[(size_t)(y - gy) * gw + x] >> 8)
                    now[gx + x] = 0;
        if (__builtin_memcmp(now, t->was + (size_t)y * w, w) != 0)
            y0 = y < y0 ? y : y0, y1 = y + 1;
    }
    if (y0 < y1 || t->lut_gen != gen)
        text_idle(t);
    if (t->lut_gen != gen) {
        t->lut_gen = gen, t->dirty = 1;
        for (uint32_t y = 0; y < h; y++)
            for (uint32_t x = 0; x < w; x++)
                if (t->flat[(size_t)y * w + x])
                    text_colour(t, x, y, lut[t->flat[(size_t)y * w + x]]);
    }
    if (y0 >= y1)
        return;
    t->dirty = 1;
    /* one row more on both sides: a letter's outline reaches into the pixels around it */
    for (uint32_t y = y0 ? y0 - 1 : 0; y < h && y <= y1; y++)
        for (uint32_t x = 0; x < w; x++) {
            const size_t i = (size_t)y * w + x;
            const uint8_t was = t->was[i], now = t->now[i];
            if (was > 1 || now > 1) {
                if (was == now)
                    continue;
                if (now <= 1)
                    text_fill(t, x, y, 0), t->flat[i] = 0;
                else {
                    if (was <= 1)
                        text_fill(t, x, y, 0xff000000);
                    text_colour(t, x, y, lut[now]), t->flat[i] = now;
                }
                continue;
            }
            const uint32_t *q = t->px + (size_t)(2 * y) * (2 * w) + 2 * x;
            if (!((q[0] | q[1] | q[2 * w] | q[2 * w + 1]) >> 24))
                continue;
            /* part of an outline: as the letter's nearest pixel */
            static const int8_t near_by[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
            int kept = 0;
            uint8_t c = 0;
            for (int k = 0; k < 8 && !kept; k++) {
                const uint32_t u = x + (uint32_t)near_by[k][0], v = y + (uint32_t)near_by[k][1];
                if (u >= w || v >= h)
                    continue;
                const uint8_t a = t->was[(size_t)v * w + u], b = t->now[(size_t)v * w + u];
                kept = a > 1 && a == b;
                if (a > 1 && b > 1 && !c)
                    c = b;
            }
            if (kept)
                continue;
            if (c)
                text_colour(t, x, y, lut[c]), t->flat[i] = c;
            else
                text_fill(t, x, y, 0), t->flat[i] = 0;
        }
    __builtin_memcpy(t->was + (size_t)y0 * w, t->now + (size_t)y0 * w, (size_t)(y1 - y0) * w);
}

/* a over b, 0xaarrggbb */
static uint32_t text_over(uint32_t a, uint32_t b)
{
    const uint32_t aa = a >> 24, ba = (b >> 24) * (255 - aa) / 255, al = aa + ba;
    uint32_t r = al << 24;
    for (int k = 0; k < 24 && al; k += 8)
        r |= ((a >> k & 255) * aa + (b >> k & 255) * ba + al / 2) / al << k;
    return r;
}

/* a sprite was merged into a bitmap that has no twin */
static void text_glyph(const uint8_t *dst, const uint8_t *src, int w, int h, int dx, int dy, int sx, int sy,
                       uint32_t flip, uint32_t cmap)
{
    const uint8_t *bits = SP(const uint8_t *, dst, 0x20);
    const uint32_t dw = F(uint32_t, dst, 4), dh = F(uint32_t, dst, 0xc), pitch = F(uint32_t, dst, 8);
    if (!bits || (F(uint8_t, dst, 0x10) & (DIB_RLE | DIB_TOP_DOWN)) || flip || sx || sy || !dw || !dh || dw > 0x1000 ||
        dh > 0x1000 || pitch < dw || (uint32_t)(dx + w) > dw || (uint32_t)(dy + h) > dh)
        return;
    const Doubled *c = doubled(src);
    if (!c || !c->dec || !c->rgba || c->w != (uint32_t)w || c->h != (uint32_t)h)
        return;
    Text *t = text_find(bits, dw, dh, pitch);
    if (!t && !(t = text_new(bits, dw, dh, pitch)))
        return;
    t->used = ++g_text_clock;
    text_follow(t, c->dec, (uint32_t)dx, (uint32_t)dy, (uint32_t)w, (uint32_t)h);
    text_idle(t);
    PlatHdSprite ps;
    memset(&ps, 0, sizeof ps);
    ps.src = c->dec, ps.src_w = c->w, ps.src_h = c->h, ps.rgba = c->rgba;
    ps.cmap = (const uint32_t *)(uintptr_t)cmap;
    const uint32_t *rgba = plat_hd_team(&ps);
    for (int y = 0; y < 2 * h; y++) {
        uint32_t *d = t->px + (size_t)(2 * dy + y) * (2 * dw) + 2 * dx;
        for (int x = 0; x < 2 * w; x++)
            if (rgba[(size_t)y * 2 * (size_t)w + (size_t)x] >> 24)
                d[x] = text_over(rgba[(size_t)y * 2 * (size_t)w + (size_t)x], d[x]);
    }
    for (int y = 0; y < h; y++) {
        const size_t at = (size_t)(dy + y) * dw + (size_t)dx;
        const uint8_t *s = bits + (size_t)(dh - 1 - (uint32_t)(dy + y)) * pitch + dx;
        for (int x = 0; x < w; x++) {
            t->was[at + (size_t)x] = s[x];
            if (c->dec[(size_t)y * (size_t)w + (size_t)x] >> 8)
                t->flat[at + (size_t)x] = 0;
        }
    }
    t->dirty = 1;
}

/* the bitmap's layer as a merge's source; 0: it has none */
static int text_source(Doubled *d, const uint8_t *bits, uint32_t w, uint32_t h, uint32_t pitch)
{
    Text *t = text_find(bits, w, h, pitch);
    if (!t)
        return 0;
    t->used = ++g_text_clock;
    text_follow(t, NULL, 0, 0, 0, 0);
    if (t->dirty) {
        text_idle(t);
        for (size_t i = 0; i < (size_t)w * h; i++)
            t->dec[i] = plain_px(t->was[i]);
        plat_hd_halve(t->px, w, h);
        plat_hd_free(t->shade);
        t->shade = plat_hd_shade(w, h, t->dec);
        t->dirty = 0;
    }
    t->queued = 1;
    d->dec = t->dec, d->rgba = t->px, d->shade = t->shade, d->w = w, d->h = h;
    return 1;
}

/* A plain bitmap was merged (blit.c, plain_raw): the colour layer's side of it. 0: the
 * whole area is to be taken from the 8-bit picture */
static int plain_merge(const uint8_t *dst, const uint8_t *src, int w, int h, int dx, int dy, int sx, int sy,
                       uint32_t flip, uint32_t cmap, const MergeEnv *e)
{
    const uint8_t *bits = SP(const uint8_t *, src, 0x20);
    const uint32_t sw = F(uint32_t, src, 4), sh = F(uint32_t, src, 0xc), pitch = F(uint32_t, src, 8);
    /* (a colour map moves its rows about, flipped ones aren't placed as a sprite's) */
    if (!plat_hd_packs_on() || !bits || (F(uint8_t, src, 0x10) & DIB_RLE) || cmap || (flip & 0xff00) || sw > 0x1000 ||
        sh > 0x1000 || pitch < sw || (uint32_t)(sx + w) > sw || (uint32_t)(sy + h) > sh ||
        !plat_hd_has_twin(SP(const uint8_t *, dst, 0x20)))
        return 0;
    const Plain *p = plain_entry(bits, sw, sh, pitch);
    MergeEnv env = *e;
    env.dither_slow = env.dither_fast = 0; /* (its shadows are never dithered) */
    Doubled d = p->d;
    const int whole = d.dec || text_source(&d, bits, sw, sh, pitch);
    if (!whole) {
        const size_t n = (size_t)w * (size_t)h;
        if (n > g_plain_n) {
            uint16_t *q = plat_heap_alloc((uint32_t)(2 * n), 0);
            if (!q)
                return 0;
            plat_heap_free(g_plain_px);
            g_plain_px = q, g_plain_n = n;
        }
        d.dec = g_plain_px, d.w = sw, d.h = sh;
    }
    PlatHdSprite ps;
    const void *at = sprite_area(&ps, &d, dst, w, h, dx, dy, sx, sy, flip, 0, &env, 0);
    ps.plain = 1;
    if (!whole) { /* the drawn part, as the picture's rows are stored */
        uint16_t *o = g_plain_px;
        for (int y = 0; y < h; y++) {
            const uint8_t *s = bits + (size_t)((int32_t)sh - 1 - (ps.sy0 + ps.dsy * y)) * pitch + ps.sx0;
            for (int x = 0; x < w; x++, s += ps.dsx)
                *o++ = plain_px(*s);
        }
        ps.copy = 1, ps.src_w = (uint32_t)w, ps.src_h = (uint32_t)h;
        ps.sx0 = ps.sy0 = 0, ps.dsx = ps.dsy = 1;
    }
    if (!at)
        return 0;
    plat_hd_sprite(at, &ps, 0);
    plat_hd_sprite(at, &ps, 1);
    return 1;
}

int hd_replay_merge(uint32_t dst, uint32_t src, int w, int h, int dx, int dy, int sx, int sy, uint32_t flip,
                    uint32_t cmap, const MergeEnv *e)
{
    uint8_t *hdr = g_hdr;
    if (!plat_hd_on())
        return 0;
    if (!twin_header((const uint8_t *)(uintptr_t)dst, hdr)) {
        if (plat_hd_packs_on())
            text_glyph((const uint8_t *)(uintptr_t)dst, (const uint8_t *)(uintptr_t)src, w, h, dx, dy, sx, sy, flip, cmap);
        return 0;
    }
    if (plain_merge((const uint8_t *)(uintptr_t)dst, (const uint8_t *)(uintptr_t)src, w, h, dx, dy, sx, sy, flip, cmap, e))
        return 1;
    const Doubled *c = doubled((const uint8_t *)(uintptr_t)src);
    if (!c)
        return 0;
    past_end((const uint8_t *)(uintptr_t)src, (const uint8_t *)(uintptr_t)dst, w, &h, &dy, sx, sy, flip);
    PlatHdSprite ps;
    const void *bits = sprite_area(&ps, c, (const uint8_t *)(uintptr_t)dst, w, h, dx, dy, sx, sy, flip, cmap, e, 0);
    if (bits)
        plat_hd_sprite(bits, &ps, 0);
    if (plat_hd_scale() == 2)
        dib_merge_rle(e, hdr, (void *)c->dib, 2 * (uint32_t)w, 2 * (uint32_t)h, 2 * dx, 2 * dy, 2 * (uint32_t)sx,
                      2 * (uint32_t)sy, flip, (const uint32_t *)(uintptr_t)cmap);
    else if (!bits)
        return 0; /* (the twin takes the picture's pixels) */
    if (bits)
        plat_hd_sprite(bits, &ps, 1);
    return 1;
}

/* What the rows of the game's brightness table (blut.dat, effects 2 and 3) multiply a colour
 * by, in 256ths, measured on its colours of middle brightness (brighter ones saturate).
 * Effect 1's table (clut40.dat) is the mean of both colours, to the nearest of the palette. */
static const uint32_t g_gains[5] = {302, 325, 351, 366, 387};

int hd_replay_fx_merge(uint32_t dst, uint32_t src, int w, int h, int dx, int dy, int sx, int sy, uint32_t flip,
                       uint32_t fx, uint32_t arg, uint32_t cmap, const FxEnv *e)
{
    uint8_t *hdr = g_hdr;
    if (!plat_hd_on() || !twin_header((const uint8_t *)(uintptr_t)dst, hdr))
        return 0;
    if (plain_merge((const uint8_t *)(uintptr_t)dst, (const uint8_t *)(uintptr_t)src, w, h, dx, dy, sx, sy, flip, 0,
                    &e->m)) /* (a plain bitmap gets neither the effect nor the map) */
        return 1;
    const Doubled *c = doubled((const uint8_t *)(uintptr_t)src);
    if (!c)
        return 0;
    past_end((const uint8_t *)(uintptr_t)src, (const uint8_t *)(uintptr_t)dst, w, &h, &dy, sx, sy, flip);
    PlatHdSprite ps;
    const int how = fx == 1                  ? PLAT_HD_MIX
                    : fx == 2                ? PLAT_HD_LIGHT
                    : fx != 3 || arg > 4     ? PLAT_HD_SHADOW_ONLY
                    : (flip & 0xff) == 0     ? PLAT_HD_GAIN
                                             : PLAT_HD_GAIN_UNDER; /* (the blitter looks up the screen's pixel) */
    if (how != PLAT_HD_MIX)
        cmap = 0; /* (as the blitter) */
    const void *bits = sprite_area(&ps, c, (const uint8_t *)(uintptr_t)dst, w, h, dx, dy, sx, sy, flip, cmap, &e->m, how);
    if (bits && how == PLAT_HD_LIGHT) {
        if (!c->light)
            ((Doubled *)c)->light = plat_hd_light(c->w, c->h, c->dec, g_gains);
        ps.light = c->light, ps.rgba = NULL; /* (its indices are levels, no colours) */
    }
    ps.gain = arg <= 4 ? g_gains[arg] : 256;
    if (bits)
        plat_hd_sprite(bits, &ps, 0);
    /* With packs the twin takes the picture's indices: a replay's differ where the blitter
     * slips at the end of a run (fx_blend), and the colours laid there would be lost */
    if (bits)
        plat_hd_sprite(bits, &ps, 1);
    else if (plat_hd_scale() == 2)
        dib_merge_fx_rle(e, hdr, (void *)c->dib, 2 * (uint32_t)w, 2 * (uint32_t)h, 2 * dx, 2 * dy, 2 * (uint32_t)sx,
                         2 * (uint32_t)sy, flip, fx, (int32_t)arg, (const uint32_t *)(uintptr_t)cmap);
    else
        return 0; /* (the same) */
    return 1;
}


/* ---- terrain tiles (packs) ---- */

/* A tile (tileblit.h) is a 64 x 32 diamond: after a 4-byte header, 32 rows 2, 6, ..., 58,
 * 64, 64, 58, ..., 2 pixels wide, centred, each but the two full ones followed by 2 unused
 * bytes. Its blitters copy the 8-bit pixels; the twin takes them (plat_hd_sync), and with
 * packs the tile's replacement (named like a sprite, by a hash of its rows, 128 x 64) is
 * laid over them in the colour layer, as a sprite's (plat_hd_sprite). */
#define TILE_W 64
#define TILE_H 32
#define TILE_BYTES 1086 /* the rows, unused bytes between them included */

typedef struct TileEntry {
    const uint8_t *bits; /* the tile's pixels */
    uint32_t sum;
    uint16_t *dec;        /* decoded: kind 3 in the diamond, 0 outside */
    uint8_t *pix;         /* its indices alone (after dec, in the same block) */
    const uint32_t *rgba; /* its replacement, or NULL */
} TileEntry;

#define TILE_CACHE 4096
static TileEntry g_tiles[TILE_CACHE];
static uint32_t g_tile_n;

static uint32_t tile_row_w(uint32_t r)
{
    return r < 15 ? 4 * r + 2 : r < 17 ? 64 : 4 * (31 - r) + 2;
}

static const TileEntry *tile_entry(const uint8_t *bits)
{
    const uint8_t *rows = bits + 4;
    const uint32_t sum = pixels_sum(rows, TILE_BYTES);
    uint32_t i = (uint32_t)(((uintptr_t)bits >> 2) * 2654435761u) % TILE_CACHE;
    for (uint32_t k = 0; k < TILE_CACHE; k++, i = (i + 1) % TILE_CACHE) {
        TileEntry *c = &g_tiles[i];
        if (!c->bits)
            break;
        if (c->bits != bits)
            continue;
        if (c->sum == sum)
            return c->dec ? c : NULL;
        plat_hd_flush();
        plat_heap_free(c->dec); /* changed since */
        c->dec = NULL, c->pix = NULL, c->rgba = NULL, c->bits = NULL;
        break;
    }
    if (!g_tiles[i].bits && g_tile_n >= TILE_CACHE * 3 / 4)
        return NULL;
    uint16_t *dec = plat_heap_alloc(TILE_W * TILE_H * 3, 1);
    if (!dec)
        return NULL;
    uint8_t *pix = (uint8_t *)(dec + TILE_W * TILE_H);
    for (uint32_t r = 0, off = 0; r < TILE_H; r++) {
        const uint32_t n = tile_row_w(r), x0 = (TILE_W - n) / 2;
        for (uint32_t x = 0; x < n; x++)
            dec[r * TILE_W + x0 + x] = (uint16_t)(0x300 | rows[off + x]), pix[r * TILE_W + x0 + x] = rows[off + x];
        off += n + (n == 64 ? 0 : 2);
    }
    TileEntry *c = &g_tiles[i];
    if (!c->bits)
        g_tile_n++;
    c->bits = bits, c->sum = sum, c->dec = dec, c->pix = pix;
    const uint64_t key = sprite_key(rows, TILE_BYTES, TILE_W, TILE_H);
    plat_hd_export(key, TILE_W, TILE_H, dec);
    uint32_t *rgba = (uint32_t *)plat_hd_pack(key, TILE_W, TILE_H); /* (ours: the entry's) */
    if (rgba) { /* in the colour layer's form (PlatHdTile) */
        for (uint32_t i = 0; i < 4 * TILE_W * TILE_H; i++)
            rgba[i] = rgba[i] >> 24 ? 0xff000000 | rgba[i] : 0;
        plat_hd_halve(rgba, TILE_W, TILE_H);
        for (uint32_t i = 4 * TILE_W * TILE_H; i < 5 * TILE_W * TILE_H; i++)
            rgba[i] = rgba[i] >> 24 ? 0xff000000 | rgba[i] : 0;
    }
    c->rgba = rgba;
    return c;
}

/* memcpy for thousands of rows a frame (the modules' own goes byte by byte) */
static inline void copy_row(uint8_t *d, const uint8_t *s, size_t n)
{
    for (; n >= 8; n -= 8, d += 8, s += 8) {
        uint64_t v;
        __builtin_memcpy(&v, s, 8);
        __builtin_memcpy(d, &v, 8);
    }
    while (n--)
        *d++ = *s++;
}

/* the tile's box before its blit: a little more than the tile, as its blitters write past it */
static uint8_t g_box[(TILE_W + 8) * (TILE_H + 4)];
static PlatHdTile g_tile;

void hd_replay_tile_begin(uint32_t dst, uint32_t tile, int x, int y, uint32_t cx, uint32_t cy)
{
    const uint8_t *d = (const uint8_t *)(uintptr_t)dst;
    g_tile.old = NULL;
    if (!plat_hd_packs_on() || !d || !tile || !(F(uint8_t, d, 0x10) & DIB_TOP_DOWN))
        return;
    const uint8_t *bits = SP(const uint8_t *, d, 0x20);
    if (!bits || !plat_hd_has_twin(bits))
        return;
    /* the blitters address rows top down: here the bitmap is top down too */
    const int32_t pw = F(int32_t, d, 4), ph = F(int32_t, d, 0xc), pitch = F(int32_t, d, 8);
    int32_t bx = x - (int32_t)cx - 4, by = y - (int32_t)cy - 2, bw = TILE_W + 8, bh = TILE_H + 4;
    if (bx < 0)
        bw += bx, bx = 0;
    if (by < 0)
        bh += by, by = 0;
    if (bx + bw > pw)
        bw = pw - bx;
    if (by + bh > ph)
        bh = ph - by;
    if (bw <= 0 || bh <= 0)
        return;
    for (int32_t r = 0; r < bh; r++)
        copy_row(g_box + (size_t)r * (size_t)bw, bits + (size_t)(by + r) * (size_t)pitch + (size_t)bx, (size_t)bw);
    g_tile.bx = bx, g_tile.by = by, g_tile.bw = (uint32_t)bw, g_tile.bh = (uint32_t)bh;
    g_tile.old = g_box;
}

static void tile_end(uint32_t dst, const uint16_t *dec, const uint8_t *pix, const uint32_t *rgba, uint32_t w,
                     uint32_t h, int x, int y, uint32_t cx, uint32_t cy)
{
    g_tile.ox = x - (int32_t)cx, g_tile.oy = y - (int32_t)cy;
    g_tile.x0 = x, g_tile.y0 = y, g_tile.x1 = x + (int32_t)w, g_tile.y1 = y + (int32_t)h;
    g_tile.src = dec, g_tile.pix = pix, g_tile.rgba = rgba;
    plat_hd_tile(SP(const uint8_t *, (const uint8_t *)(uintptr_t)dst, 0x20), &g_tile);
    g_tile.old = NULL;
}

void hd_replay_tile(uint32_t dst, uint32_t tile, uint32_t w, uint32_t h, int x, int y, uint32_t cx, uint32_t cy)
{
    if (!g_tile.old)
        return;
    const uint8_t *bits = SP(const uint8_t *, (const uint8_t *)(uintptr_t)tile, 0x20);
    const TileEntry *c = bits ? tile_entry(bits) : NULL;
    if (!c) {
        g_tile.old = NULL;
        return;
    }
    tile_end(dst, c->dec, c->pix, c->rgba, w, h, x, y, cx, cy);
}

void hd_replay_tile_fill(uint32_t dst, int x, int y)
{
    static uint16_t dec[TILE_W * TILE_H];
    static uint8_t pix[TILE_W * TILE_H];
    if (!g_tile.old)
        return;
    if (!dec[TILE_W / 2])
        for (uint32_t r = 0; r < TILE_H; r++) {
            const uint32_t n = tile_row_w(r), x0 = (TILE_W - n) / 2;
            for (uint32_t i = 0; i < n; i++)
                dec[r * TILE_W + x0 + i] = 0x300 | 10, pix[r * TILE_W + x0 + i] = 10;
        }
    tile_end(dst, dec, pix, NULL, TILE_W, TILE_H, x, y, 0, 0);
}
