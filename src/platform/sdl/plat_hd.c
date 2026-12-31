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
 * shadow, which darkens it as the palette's shadow darkened the index.
 *
 * The colour layers' work isn't done at once: it is queued in its order, and painted by all
 * processor cores when it is needed (at the latest for the frame), each on strips of rows of
 * its own, so the result is that of painting in order.
 *
 * Where the screen has no room for 2x (the wide view), the twins are kept at the picture's
 * own size instead: a quarter of the work. Replacements, shadows and team colours then come
 * from copies made half as large, each pixel the mean of its four. */
#include "sdl_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stddef.h>
/* SDL's functions, not its macros for the C library's names: the program has its own under
 * those (common/minicrt.c), which go byte by byte */
#undef SDL_memcpy
#undef SDL_memmove
#undef SDL_memset
#undef SDL_memcmp
#if defined __i386__ || defined __x86_64__
#include <emmintrin.h>
#endif

#define MAX_TWINS 32

typedef struct Twin {
    const uint8_t *bits; /* the block (its first row's address) */
    int32_t pitch;       /* bytes per row */
    uint32_t w, h;       /* in pixels, 8 bits each */
    uint8_t *hd;         /* w x h times g_s, g_s * pitch bytes per row */
    uint32_t *rgb;       /* the colour layer, as hd; NULL until a replacement is drawn */
} Twin;

static uint32_t g_s = 2; /* the twins' pixels per pixel of the picture: 2 or 1 */

uint32_t plat_hd_scale(void) { return g_s; }

/* ---- the workers ---- */

#define MAX_THREADS 8
static SDL_Semaphore *g_wake, *g_done;
static int g_workers; /* threads besides the game's */
static void (*g_part_fn)(int part);
static int g_parts;
static SDL_AtomicInt g_next_part;

static void parts_work(void)
{
    for (int i; (i = SDL_AddAtomicInt(&g_next_part, 1)) < g_parts;)
        g_part_fn(i);
}

static int SDLCALL worker(void *ud)
{
    (void)ud;
    for (;;) {
        SDL_WaitSemaphore(g_wake);
        parts_work();
        SDL_SignalSemaphore(g_done);
    }
    return 0;
}

/* fn(0) .. fn(parts - 1), on all cores; back when all are done */
void hd_parallel(void (*fn)(int), int parts)
{
    static int ready;
    if (!ready) {
        ready = 1;
        int n = SDL_GetNumLogicalCPUCores();
        const char *e = SDL_getenv("DOMINION_HD_THREADS"); /* (for tests) */
        n = e ? SDL_atoi(e) : n;
        n = n > MAX_THREADS ? MAX_THREADS : n;
        g_wake = SDL_CreateSemaphore(0), g_done = SDL_CreateSemaphore(0);
        while (g_wake && g_done && g_workers < n - 1) {
            SDL_Thread *t = SDL_CreateThread(worker, "hd", NULL);
            if (!t)
                break;
            SDL_DetachThread(t);
            g_workers++;
        }
    }
    g_part_fn = fn, g_parts = parts;
    SDL_SetAtomicInt(&g_next_part, 0);
    for (int i = 0; i < g_workers; i++)
        SDL_SignalSemaphore(g_wake);
    parts_work();
    for (int i = 0; i < g_workers; i++)
        SDL_WaitSemaphore(g_done);
}

/* ---- the queue ---- */

enum { JOB_CLEAR, JOB_SPRITE, JOB_TILE };
typedef struct Job {
    int kind;
    int32_t x0, y0, x1, y1; /* what it may write, in the block's pixels */
    uint32_t *rgb;          /* the twin's colour layer, and its row in pixels */
    size_t hp;
    size_t old, row; /* copies in g_arena: what was there before; a tile's: what is now */
    int plain;       /* a tile's: all of it shows the tile, nothing else changed (no copies) */
    uint32_t keep[3];
    union {
        PlatHdSprite s;
        PlatHdTile t;
    } u;
} Job;

#define JOBS_MAX 16384
#define ARENA_MAX (48u << 20)
static Job *g_jobs;
static uint32_t g_job_n, g_job_cap;
static uint8_t *g_arena;
static size_t g_arena_n, g_arena_cap;

static void sprite_rows(const Job *j, int32_t ya, int32_t yb);
static void tile_rows(const Job *j, int32_t ya, int32_t yb);

#define STRIPS 32
static int32_t g_strip_h;

static void strip(int part)
{
    const int32_t top = part * g_strip_h, end = part == STRIPS - 1 ? INT32_MAX : top + g_strip_h;
    for (uint32_t i = 0; i < g_job_n; i++) {
        const Job *j = &g_jobs[i];
        const int32_t ya = j->y0 > top ? j->y0 : top, yb = j->y1 < end ? j->y1 : end;
        if (ya >= yb)
            continue;
        if (j->kind == JOB_SPRITE)
            sprite_rows(j, ya, yb);
        else if (j->kind == JOB_TILE)
            tile_rows(j, ya, yb);
        else
            for (int32_t r = (int32_t)g_s * ya; r < (int32_t)g_s * yb; r++)
                SDL_memset(j->rgb + (size_t)r * j->hp + g_s * (size_t)j->x0, 0, 4 * g_s * (size_t)(j->x1 - j->x0));
    }
}

/* the queue painted; before anything reads or writes a colour layer, or frees what a job uses */
void plat_hd_flush(void)
{
    if (!g_job_n)
        return;
    int32_t h = 0;
    for (uint32_t i = 0; i < g_job_n; i++)
        h = g_jobs[i].y1 > h ? g_jobs[i].y1 : h;
    g_strip_h = h / STRIPS + 1;
    hd_parallel(strip, STRIPS);
    g_job_n = 0, g_arena_n = 0;
}

static Job *job_new(Twin *t, int kind, int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    if (g_job_n == g_job_cap) {
        if (g_job_n < JOBS_MAX) {
            const uint32_t c = g_job_cap ? 2 * g_job_cap : 1024;
            Job *p = realloc(g_jobs, c * sizeof *p);
            if (p)
                g_jobs = p, g_job_cap = c;
        }
        if (g_job_n == g_job_cap)
            return NULL;
    }
    Job *j = &g_jobs[g_job_n++];
    j->kind = kind, j->x0 = x0, j->y0 = y0, j->x1 = x1, j->y1 = y1;
    j->rgb = t->rgb, j->hp = g_s * (size_t)t->pitch;
    return j;
}

/* the arena n bytes large, at least */
static int arena_grow(size_t n)
{
    if (n <= g_arena_cap)
        return 1;
    size_t c = g_arena_cap ? g_arena_cap : 1u << 20;
    while (c < n)
        c *= 2;
    uint8_t *p = realloc(g_arena, c);
    if (!p)
        return 0;
    g_arena = p, g_arena_cap = c;
    return 1;
}

/* room for one more job and n bytes of copies: the queue painted first if it is full */
static int queue_room(size_t n)
{
    if (g_job_n >= JOBS_MAX || g_arena_n + n > ARENA_MAX)
        plat_hd_flush();
    return arena_grow(g_arena_n + n);
}

/* the colour layer of w x h of the picture's pixels from (x, y) cleared */
static void rgb_clear(Twin *t, uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    if (!t->rgb || !w || y >= t->h)
        return;
    h = h > t->h - y ? t->h - y : h;
    if (g_job_n) { /* one row more of the last one? */
        Job *l = &g_jobs[g_job_n - 1];
        if (l->kind == JOB_CLEAR && l->rgb == t->rgb && l->x0 == (int32_t)x && l->x1 == (int32_t)(x + w) &&
            l->y1 == (int32_t)y) {
            l->y1 += (int32_t)h;
            return;
        }
    }
    queue_room(0);
    if (job_new(t, JOB_CLEAR, (int32_t)x, (int32_t)y, (int32_t)(x + w), (int32_t)(y + h)))
        return;
    plat_hd_flush(); /* (no memory for it) */
    for (uint32_t r = g_s * y; r < g_s * (y + h); r++)
        SDL_memset(t->rgb + (size_t)r * g_s * (size_t)t->pitch + g_s * (size_t)x, 0, 4 * g_s * (size_t)w);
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
    uint8_t *hd = calloc((size_t)pitch * g_s * g_s, h);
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
    plat_hd_flush();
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

int plat_hd_has_twin(const void *bits)
{
    for (int i = 0; i < g_twin_n; i++)
        if (g_twins[i].bits == bits)
            return 1;
    return 0;
}

/* n pixels at s, each twice, to d */
#if defined __i386__ || defined __x86_64__
__attribute__((target("sse2")))
#endif
static void double_row(uint8_t *d, const uint8_t *s, uint32_t n)
{
    uint32_t k = 0;
#if defined __i386__ || defined __x86_64__
    for (; k + 16 <= n; k += 16) {
        const __m128i v = _mm_loadu_si128((const __m128i *)(s + k));
        _mm_storeu_si128((__m128i *)(d + 2 * k), _mm_unpacklo_epi8(v, v));
        _mm_storeu_si128((__m128i *)(d + 2 * k + 16), _mm_unpackhi_epi8(v, v));
    }
#endif
    for (; k < n; k++)
        d[2 * k] = d[2 * k + 1] = s[k];
}

/* how many of the n pixels at s the twin's row d agrees with, from the first on (or fewer:
 * the caller looks at the next one itself) */
#if defined __i386__ || defined __x86_64__
__attribute__((target("sse2")))
static uint32_t same_run(const uint8_t *s, const uint8_t *d, uint32_t n)
{
    const __m128i low = _mm_set1_epi16(255);
    uint32_t k = 0;
    for (; k + 16 <= n; k += 16) {
        const __m128i a = _mm_and_si128(_mm_loadu_si128((const __m128i *)(d + 2 * k)), low);
        const __m128i b = _mm_and_si128(_mm_loadu_si128((const __m128i *)(d + 2 * k + 16)), low);
        const __m128i c = _mm_loadu_si128((const __m128i *)(s + k));
        const int m = _mm_movemask_epi8(_mm_cmpeq_epi8(_mm_packus_epi16(a, b), c));
        if (m != 0xffff)
            return k + (uint32_t)__builtin_ctz(~(unsigned)m);
    }
    while (k < n && d[2 * k] == s[k])
        k++;
    return k;
}
#else
static uint32_t same_run(const uint8_t *s, const uint8_t *d, uint32_t n)
{
    uint32_t k = 0;
    while (k < n && d[2 * k] == s[k])
        k++;
    return k;
}
#endif

/* how many of the n pixels at a and b are the same, from the first on (or fewer) */
static inline uint32_t same_bytes(const uint8_t *a, const uint8_t *b, uint32_t n)
{
    uint32_t k = 0;
    for (; k + 8 <= n; k += 8) {
        uint64_t x, y;
        __builtin_memcpy(&x, a + k, 8);
        __builtin_memcpy(&y, b + k, 8);
        if (x != y)
            break;
    }
    while (k < n && a[k] == b[k])
        k++;
    return k;
}

/* the twin's indices of n pixels from (x, y) become those at s */
static void put_row(Twin *t, uint32_t x, uint32_t y, const uint8_t *s, uint32_t n)
{
    const size_t hp = g_s * (size_t)t->pitch;
    uint8_t *d = t->hd + (size_t)(g_s * y) * hp + g_s * (size_t)x;
    if (g_s == 1) {
        SDL_memcpy(d, s, n);
        return;
    }
    double_row(d, s, n);
    double_row(d + hp, s, n);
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
        put_row(t, x, y, row, n);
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
        const uint8_t *d = t->hd + (size_t)(g_s * y) * g_s * (size_t)t->pitch + g_s * (size_t)x;
        for (uint32_t k = 0;;) {
            k += g_s == 1 ? same_bytes(row + k, d + k, n - k) : same_run(row + k, d + 2 * k, n - k);
            if (k >= n)
                break;
            const uint32_t from = k;
            while (k < n && d[g_s * k] != row[k])
                k++;
            put_row(t, x + from, y, row + from, k - from);
            rgb_clear(t, x + from, y, k - from, 1);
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
        for (int32_t r = (int32_t)g_s * y; r < (int32_t)g_s * (y + h); r++)
            SDL_memset(t->hd + (size_t)r * g_s * (size_t)t->pitch + g_s * (size_t)x, color, g_s * (size_t)w);
        rgb_clear(t, (uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h);
        return;
    }
}

void hd_copy(const void *dbits, int32_t dx, int32_t dy, const void *sbits, int32_t sx, int32_t sy, int32_t w, int32_t h)
{
    plat_hd_flush();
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
    const int32_t k = (int32_t)g_s;
    for (int32_t r = 0; r < k * h; r++)
        SDL_memmove(d + (size_t)(k * dy + r) * (size_t)(k * dt->pitch) + g_s * (size_t)dx,
                    s + (size_t)(k * sy + r) * (size_t)(k * st->pitch) + g_s * (size_t)sx, g_s * (size_t)w);
    if (st->rgb && !dt->rgb)
        dt->rgb = calloc((size_t)dt->pitch * 4, (size_t)dt->h * g_s * g_s);
    if (!st->rgb || !dt->rgb) {
        rgb_clear(dt, (uint32_t)dx, (uint32_t)dy, (uint32_t)w, (uint32_t)h);
        return;
    }
    for (int32_t r = 0; r < k * h; r++)
        SDL_memmove(dt->rgb + (size_t)(k * dy + r) * (size_t)(k * dt->pitch) + g_s * (size_t)dx,
                    st->rgb + (size_t)(k * sy + r) * (size_t)(k * st->pitch) + g_s * (size_t)sx, 4 * g_s * (size_t)w);
}

/* the twins made again at another scale, from the pictures: the colours come as things are
 * drawn again (the battle: with the next frame) */
static void set_scale(uint32_t scale)
{
    if (scale == g_s)
        return;
    plat_hd_flush();
    g_s = scale;
    for (int i = 0; i < g_twin_n;) {
        Twin *t = &g_twins[i];
        free(t->hd);
        free(t->rgb);
        t->rgb = NULL;
        if (!(t->hd = calloc((size_t)t->pitch * g_s * g_s, t->h))) {
            g_twins[i] = g_twins[--g_twin_n];
            continue;
        }
        plat_hd_written(t->bits, t->pitch, t->w, t->h);
        i++;
    }
}

/* after a picture of 2w x 2h (0xaarrggbb) its copy of w x h, each pixel the mean of its four */
void plat_hd_halve(uint32_t *px, uint32_t w, uint32_t h)
{
    uint32_t *d = px + 4 * (size_t)w * h;
    const size_t rw = 2 * (size_t)w;
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++) {
            const uint32_t *q = px + 2 * (size_t)y * rw + 2 * (size_t)x, four[4] = {q[0], q[1], q[rw], q[rw + 1]};
            uint32_t a = 0, c[3] = {0, 0, 0};
            for (int i = 0; i < 4; i++) {
                const uint32_t al = four[i] >> 24;
                a += al;
                for (int k = 0; k < 3; k++)
                    c[k] += al * (four[i] >> (8 * k) & 255);
            }
            uint32_t o = (a + 2) / 4 << 24;
            for (int k = 0; k < 3 && a; k++)
                o |= (c[k] + a / 2) / a << (8 * k);
            *d++ = a ? o : 0;
        }
}

/* ---- packs (milestone 3) ---- */

static uint32_t g_lut[256]; /* the last frame's palette, as it is without a fade */
static size_t g_old;        /* a sprite's area before its replay, in g_arena */
static int g_have_old;      /* taken for the sprite being drawn */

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
/* a bell of 0.8 pixels: the original's columns (rows) -2..2 from the left and right half */
static const uint8_t bell[2][5] = {{6, 41, 61, 19, 1}, {1, 19, 61, 41, 6}};

/* after a mask of 2w x 2h its copy of w x h, each pixel the mean of its four */
static void mask_halve(uint8_t *out, size_t w, size_t h)
{
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++) {
            const uint8_t *q = out + 4 * y * w + 2 * x;
            out[4 * w * h + y * w + x] = (uint8_t)((q[0] + q[1] + q[2 * w] + q[2 * w + 1] + 2) / 4);
        }
}

const uint8_t *plat_hd_light(uint32_t w, uint32_t h, const uint16_t *src, const uint32_t *gains)
{
    uint8_t *out = calloc((size_t)w * h, 5);
    if (!out)
        return NULL;
    for (int32_t y = 0; y < (int32_t)h; y++)
        for (int32_t x = 0; x < (int32_t)w; x++)
            for (int q = 0; q < 4; q++) {
                uint32_t sum = 0, all = 0;
                for (int32_t v = -2; v <= 2; v++)
                    for (int32_t u = -2; u <= 2; u++) {
                        const uint32_t k = (uint32_t)bell[q & 1][u + 2] * bell[q >> 1][v + 2];
                        all += k;
                        if (x + u < 0 || y + v < 0 || x + u >= (int32_t)w || y + v >= (int32_t)h)
                            continue;
                        const uint32_t c = src[(size_t)(y + v) * w + (size_t)(x + u)], i = (c & 255) - 2;
                        sum += c >> 8 == 3 && i < 5 ? k * (gains[i] - 256) : 0;
                    }
                sum = (sum + all / 2) / all;
                out[(2 * (size_t)y + (size_t)(q >> 1)) * 2 * w + 2 * (size_t)x + (size_t)(q & 1)] =
                    (uint8_t)(sum > 255 ? 255 : sum);
            }
    mask_halve(out, w, h);
    return out;
}

const uint8_t *plat_hd_shade(uint32_t w, uint32_t h, const uint16_t *src)
{
    size_t i = 0;
    const size_t n = (size_t)w * h;
    while (i < n && src[i] >> 8 != 1)
        i++;
    uint8_t *out = i < n ? calloc(n, 5) : NULL; /* at 2x, then at 1x */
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
    mask_halve(out, w, h);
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

/* c made brighter, 256ths */
static uint32_t brighten(uint32_t c, uint32_t gain)
{
    uint32_t r = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        const uint32_t v = (c >> sh & 255) * gain >> 8;
        r |= (v > 255 ? 255 : v) << sh;
    }
    return r;
}

/* the same after an effect merge's pixel: a as above, or without a replacement the
 * original's own colour (its alpha 255 where it drew; not in the team's colours), light from the light mask */
static uint32_t effect_px(const PlatHdSprite *s, uint32_t cur, uint32_t a, uint32_t kind, uint32_t light, uint32_t shade,
                          const uint32_t *keep, uint8_t old)
{
    const uint32_t under0 = cur >> 24 ? cur : g_lut[old];
    uint32_t under = shade ? darken(under0, shade, keep) : under0;
    const uint32_t al = a >> 24;
    switch (s->effect) {
    case PLAT_HD_MIX:
        under = blend((al + 1) / 2 << 24 | (a & 0xffffff), under);
        break;
    case PLAT_HD_GAIN:
        under = blend(al << 24 | brighten(a, s->gain), under);
        break;
    case PLAT_HD_GAIN_UNDER:
        under = blend(al << 24 | brighten(under, s->gain), under);
        break;
    case PLAT_HD_LIGHT:
        under = brighten(under, 256 + light);
        break;
    }
    /* (nothing to do; but where the merge drew, its index would show without a colour here) */
    return under == under0 && (cur >> 24 || !kind) ? cur : 0xff000000 | (under & 0xffffff);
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
    plat_hd_flush();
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
    const size_t bytes = (size_t)s->src_w * s->src_h * 20; /* at 2x, then at 1x */
    if (!t) {
        if (g_team_bytes + bytes > TEAM_MAX)
            team_drop();
        if (!(t = calloc(1, sizeof *t)))
            return s->rgba;
        t->rgba = s->rgba, t->map = map, t->next = *b, *b = t;
        g_team_bytes += bytes;
    }
    if (t->px) /* made again: queued sprites use the old one */
        plat_hd_flush();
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
    SDL_memcpy(t->px, s->rgba, bytes);
    team_paint(t->px, s);
    plat_hd_halve(t->px, s->src_w, s->src_h);
    return t->px;
}

const uint32_t *plat_hd_team(const PlatHdSprite *s) { return s->cmap && s->rgba ? team_image(s) : s->rgba; }

const uint32_t *plat_hd_palette(uint32_t *gen)
{
    *gen = g_lut_gen;
    return g_lut;
}

void plat_hd_free(const void *p) { free((void *)(uintptr_t)p); }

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
    const size_t hp = g_s * (size_t)t->pitch, aw = g_s * (size_t)(x1 - x0), ah = g_s * (size_t)(y1 - y0);
    if (phase == 0) { /* the indices under it */
        g_have_old = 0;
        if (!t->rgb && !s->rgba)
            return;
        if (!queue_room(aw * ah))
            return;
        g_old = g_arena_n;
        for (size_t y = 0; y < ah; y++)
            SDL_memcpy(g_arena + g_old + y * aw, t->hd + (g_s * (size_t)y0 + y) * hp + g_s * (size_t)x0, aw);
        g_have_old = 1;
        return;
    }
    if (g_s == 1 || s->effect || s->plain) /* (nothing was replayed: the picture has what the merge drew) */
        for (int32_t y = y0; y < y1; y++)
            put_row(t, (uint32_t)x0, (uint32_t)y, t->bits + (size_t)y * (size_t)t->pitch + x0, (uint32_t)(x1 - x0));
    if (!g_have_old)
        return;
    if (!t->rgb && !(t->rgb = calloc((size_t)t->pitch * 4, (size_t)t->h * g_s * g_s)))
        return;
    const uint32_t *rgba = !s->rgba ? NULL : s->cmap ? team_image(s) : s->rgba;
    if (g_job_n >= JOBS_MAX)
        plat_hd_flush();
    /* (a flush since phase 0 has painted what was queued before; the copy is still there) */
    size_t end = g_old + aw * ah, row = 0;
    if (s->copy) { /* the source after the old indices */
        const size_t n = 2 * (size_t)s->src_w * s->src_h;
        row = (end + 1) & ~(size_t)1, end = row + n;
        if (!arena_grow(end))
            return;
        SDL_memcpy(g_arena + row, s->src, n);
        /* the plain blitter may write a transparent pixel's 0 beside a shadow: it is drawn too */
        uint16_t *c = (uint16_t *)(void *)(g_arena + row);
        for (int32_t y = y0; y < y1; y++)
            for (int32_t x = x0; x < x1; x++) {
                uint16_t *k = &c[(size_t)(y - s->y) * s->src_w + (size_t)(x - s->x)];
                if (!*k && g_arena[g_old + g_s * (size_t)(y - y0) * aw + g_s * (size_t)(x - x0)] !=
                               t->bits[(size_t)y * (size_t)t->pitch + (size_t)x])
                    *k = 0x300;
            }
    }
    Job *j = job_new(t, JOB_SPRITE, x0, y0, x1, y1);
    if (!j)
        return;
    j->u.s = *s;
    j->u.s.rgba = rgba;
    SDL_memcpy(j->keep, shadow_keeps(s->shadow), sizeof j->keep);
    j->old = g_old, j->row = row;
    g_arena_n = end;
}

/* a sprite's rows ya to yb (end excluded) in the colour layer */
static void sprite_rows(const Job *job, int32_t ya, int32_t yb)
{
    /* (the fields in locals: the stores below could alias them) */
    const PlatHdSprite *s = &job->u.s;
    uint32_t *rgb = job->rgb;
    const size_t hp = job->hp, aw = g_s * (size_t)(job->x1 - job->x0);
    const int32_t x0 = job->x0, x1 = job->x1, y0 = job->y0;
    const uint8_t *before = g_arena + job->old;
    const uint32_t *rgba = s->rgba, *keep = job->keep;
    const uint8_t *shade = s->shade;
    const uint16_t *src = s->copy ? (const uint16_t *)(const void *)(g_arena + job->row) : s->src;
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
    for (int32_t y = ya; y < yb; y++) {
        const int32_t sy = sy0 + dsy * (y - syp);
        if (sy < 0 || sy >= sh)
            continue;
        const uint16_t *srow = src + (size_t)sy * (size_t)sw;
        if (s->effect) {
            const int32_t k = (int32_t)g_s;
            for (int32_t j = 0; j < k; j++) {
                const size_t ty = (size_t)(k * y + j);
                uint32_t *rr = rgb + ty * hp;
                const uint8_t *oo = before + (size_t)(k * (y - y0) + j) * aw - k * (ptrdiff_t)x0;
                const size_t at = k == 1 ? (4 * (size_t)sh + (size_t)sy) * (size_t)sw
                                         : (size_t)(2 * sy + (dsy > 0 ? j : 1 - j)) * rw;
                for (int32_t x = xa; x < xb; x++) {
                    const int32_t sx = sx0 + dsx * (x - sxp);
                    const uint32_t kind = srow[sx] >> 8;
                    for (int32_t i = 0; i < k; i++) {
                        const size_t p = (size_t)(k * x + i), q = at + (size_t)(k * sx + (k == 1 || dsx > 0 ? i : 1 - i));
                        rr[p] = effect_px(s, rr[p], rgba ? rgba[q] : kind == 3 ? 0xff000000 | g_lut[srow[sx] & 255] : 0,
                                          kind, s->light ? s->light[q] : 0, shade ? shade[q] : 0, keep, oo[p]);
                    }
                }
            }
            continue;
        }
        if (g_s == 1) {
            const size_t at = (4 * (size_t)sh + (size_t)sy) * (size_t)sw; /* the row at 1x */
            uint32_t *rr = rgb + (size_t)y * hp;
            const uint8_t *oo = before + (size_t)(y - y0) * aw - x0;
            const uint32_t *ar = rgba ? rgba + at : NULL;
            const uint8_t *sr = shade ? shade + at : NULL;
            int32_t sx = sx0 + dsx * (xa - sxp);
            for (int32_t x = xa; x < xb; x++, sx += dsx) {
                const uint32_t kind = srow[sx] >> 8;
                if (ar && ar[sx] >> 24 == 255)
                    rr[x] = ar[sx];
                else if (kind || ar || sr)
                    rr[x] = sprite_px(rr[x], ar ? ar[sx] : 0, ar != NULL, kind, sr ? sr[sx] : kind == 1 ? 255 : 0, keep,
                                      oo[x]);
            }
            continue;
        }
        for (int j = 0; j < 2; j++) {
            const size_t ty = 2 * (size_t)y + (size_t)j;
            uint32_t *rr = rgb + ty * hp;
            const uint8_t *oo = before + (ty - 2 * (size_t)y0) * aw - 2 * (size_t)x0;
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

/* the pixels of row y in the diamond and asked for: from *a to *b (end excluded; 0, 0: none) */
static inline void tile_span(const PlatHdTile *s, int32_t y, int32_t bx0, int32_t bx1, int32_t *a, int32_t *b)
{
    const int32_t v = y - s->oy;
    *a = *b = 0;
    if (v < 0 || v >= TILE_H || y < s->y0 || y >= s->y1)
        return;
    const int32_t n = v < 15 ? 4 * v + 2 : v < 17 ? 64 : 4 * (31 - v) + 2, lo = s->ox + (TILE_W - n) / 2;
    int32_t l = lo > s->x0 ? lo : s->x0, r = lo + n < s->x1 ? lo + n : s->x1;
    l = l < bx0 ? bx0 : l, r = r > bx1 ? bx1 : r;
    if (l < r)
        *a = l, *b = r;
}

void plat_hd_tile(const void *bits, const PlatHdTile *s)
{
    Twin *t = twin_of(bits);
    if (!t || !s->src || !s->old)
        return;
    if (!t->rgb && s->rgba && !(t->rgb = calloc((size_t)t->pitch * 4, (size_t)t->h * g_s * g_s)))
        return;
    const int32_t bx0 = s->bx < 0 ? 0 : s->bx, by0 = s->by < 0 ? 0 : s->by;
    const int32_t bx1 = s->bx + (int32_t)s->bw > (int32_t)t->w ? (int32_t)t->w : s->bx + (int32_t)s->bw;
    const int32_t by1 = s->by + (int32_t)s->bh > (int32_t)t->h ? (int32_t)t->h : s->by + (int32_t)s->bh;
    if (bx0 >= bx1 || by0 >= by1)
        return;
    /* nearly always the span shows the tile and nothing else changed */
    int plain = s->pix != NULL;
    for (int32_t y = by0; y < by1 && plain; y++) {
        int32_t a, b;
        tile_span(s, y, bx0, bx1, &a, &b);
        const uint8_t *row = t->bits + (size_t)y * (size_t)t->pitch;
        const uint8_t *old = s->old + (size_t)(y - s->by) * s->bw - s->bx;
        if (a >= b)
            plain = same_bytes(row + bx0, old + bx0, (uint32_t)(bx1 - bx0)) == (uint32_t)(bx1 - bx0);
        else
            plain = same_bytes(row + a, s->pix + (size_t)(y - s->oy) * TILE_W + (a - s->ox), (uint32_t)(b - a)) ==
                        (uint32_t)(b - a) &&
                    same_bytes(row + bx0, old + bx0, (uint32_t)(a - bx0)) == (uint32_t)(a - bx0) &&
                    same_bytes(row + b, old + b, (uint32_t)(bx1 - b)) == (uint32_t)(bx1 - b);
    }
    /* the indices at once: the span, and elsewhere what changed */
    for (int32_t y = by0; y < by1; y++) {
        int32_t a, b;
        tile_span(s, y, bx0, bx1, &a, &b);
        const uint8_t *row = t->bits + (size_t)y * (size_t)t->pitch;
        const uint8_t *old = s->old + (size_t)(y - s->by) * s->bw - s->bx;
        for (int32_t x = bx0; !plain && (x += (int32_t)same_bytes(row + x, old + x, (uint32_t)(bx1 - x))) < bx1; x++)
            put_row(t, (uint32_t)x, (uint32_t)y, row + x, 1);
        if (a < b)
            put_row(t, (uint32_t)a, (uint32_t)y, row + a, (uint32_t)(b - a));
    }
    if (!t->rgb)
        return;
    const size_t bw = (size_t)(bx1 - bx0), n = plain ? 0 : bw * (size_t)(by1 - by0);
    if (!queue_room(2 * n))
        return;
    Job *j = job_new(t, JOB_TILE, bx0, by0, bx1, by1);
    if (!j)
        return;
    j->u.t = *s, j->plain = plain;
    if (plain)
        return;
    j->old = g_arena_n, j->row = g_arena_n + n;
    g_arena_n += 2 * n;
    for (int32_t y = by0; y < by1; y++) {
        SDL_memcpy(g_arena + j->old + (size_t)(y - by0) * bw, s->old + (size_t)(y - s->by) * s->bw + (bx0 - s->bx), bw);
        SDL_memcpy(g_arena + j->row + (size_t)(y - by0) * bw, t->bits + (size_t)y * (size_t)t->pitch + bx0, bw);
    }
}

/* a tile's rows ya to yb (end excluded) in the colour layer */
static void tile_rows(const Job *job, int32_t ya, int32_t yb)
{
    const PlatHdTile *s = &job->u.t;
    const size_t hp = job->hp, bw = (size_t)(job->x1 - job->x0);
    const int32_t bx0 = job->x0, bx1 = job->x1;
    for (int32_t y = ya; y < yb; y++) {
        const int32_t v = y - s->oy, vc = v < 0 ? 0 : v >= TILE_H ? TILE_H - 1 : v;
        int32_t a, b;
        tile_span(s, y, bx0, bx1, &a, &b);
        /* (at 1x r1 is r0 and p1 is p0) */
        const ptrdiff_t k = (ptrdiff_t)g_s, q = k - 1;
        uint32_t *r0 = job->rgb + (size_t)(k * y) * hp, *r1 = r0 + (size_t)q * hp;
        const uint32_t *p0 = !s->rgba ? NULL
                             : k == 2 ? s->rgba + (size_t)(2 * vc) * (2 * TILE_W) - 2 * (ptrdiff_t)s->ox
                                      : s->rgba + (4 * TILE_H + (size_t)vc) * TILE_W - s->ox;
        const uint32_t *p1 = p0 ? p0 + q * 2 * TILE_W : NULL;
        if (job->plain) {
            const size_t n = 4 * g_s * (size_t)(b - a);
            for (ptrdiff_t i = 0; n && i < k; i++) {
                if (p0)
                    SDL_memcpy((i ? r1 : r0) + k * a, (i ? p1 : p0) + k * a, n);
                else
                    SDL_memset((i ? r1 : r0) + k * a, 0, n);
            }
            continue;
        }
        const uint8_t *row = g_arena + job->row + (size_t)(y - job->y0) * bw - bx0;
        const uint8_t *old = g_arena + job->old + (size_t)(y - job->y0) * bw - bx0;
        /* the tile's row v (or the nearest) spans lo..hi in the picture */
        const int32_t n = vc < 15 ? 4 * vc + 2 : vc < 17 ? 64 : 4 * (31 - vc) + 2;
        const int32_t lo = s->ox + (TILE_W - n) / 2, hi = lo + n - 1;
        const uint16_t *src = s->src + (size_t)vc * TILE_W - s->ox;
        /* a span that shows the tile all along, at once */
        const uint32_t span = (uint32_t)(b - a);
        const int whole = span && s->pix && same_bytes(row + a, s->pix + (size_t)vc * TILE_W + (a - s->ox), span) == span;
        for (ptrdiff_t i = 0; whole && i < k; i++) {
            if (p0)
                SDL_memcpy((i ? r1 : r0) + k * a, (i ? p1 : p0) + k * a, 4 * g_s * (size_t)span);
            else
                SDL_memset((i ? r1 : r0) + k * a, 0, 4 * g_s * (size_t)span);
        }
        for (int32_t x = bx0; x < bx1; x++) {
            if (whole && x >= a && x < b)
                x = b;
            if (whole || !span) { /* on to the next change */
                const int32_t to = whole && x < a ? a : bx1;
                x += (int32_t)same_bytes(row + x, old + x, (uint32_t)(to - x));
                if (x == bx1)
                    break;
                if (x == to) {
                    x = b - 1; /* past the span, with the loop's step */
                    continue;
                }
            }
            const uint8_t c = row[x];
            const int in = v == vc && x >= lo && x <= hi, shows = in && (src[x] & 255) == c;
            /* left as it was, its colours stay; but where the tile was asked for and shows,
             * they are the tile's */
            if (c == old[x] && !(shows && x >= a && x < b))
                continue;
            /* the tile's colours, past the diamond those of the row's nearest pixel */
            const int32_t su = in ? x : x < lo ? lo : hi;
            if (p0 && (shows || !in)) {
                r0[k * x] = p0[k * su], r0[k * x + q] = p0[k * su + q];
                r1[k * x] = p1[k * su], r1[k * x + q] = p1[k * su + q];
            } else {
                r0[k * x] = r0[k * x + q] = r1[k * x] = r1[k * x + q] = 0;
            }
        }
    }
}

static uint64_t *g_pack_keys; /* the pack's file names, sorted */
static size_t g_pack_n;
#define WARM_BUFFER 65536
#define WARM_RAM 3000 /* MB the machine must have for it */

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

/* The pack's files are read once in the background and forgotten: the system keeps them in
 * its file cache then, while it has the memory. A picture is loaded when it is first drawn,
 * and a disk asked for a single file now and then can take a tenth of a second to answer. */
static SDL_EnumerationResult SDLCALL warm_entry(void *ud, const char *dir, const char *name)
{
    char fn[1300];
    SDL_snprintf(fn, sizeof fn, "%s%s", dir, name); /* (dir ends with a separator) */
    SDL_IOStream *f = SDL_strstr(name, ".png") ? SDL_IOFromFile(fn, "rb") : NULL;
    if (f) {
        while (SDL_ReadIO(f, ud, WARM_BUFFER) == WARM_BUFFER)
            ;
        SDL_CloseIO(f);
    }
    return SDL_ENUM_CONTINUE;
}

static int SDLCALL warm(void *ud)
{
    (void)ud;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    void *buf = SDL_malloc(WARM_BUFFER);
    if (buf)
        SDL_EnumerateDirectory(g_pack_dir, warm_entry, buf);
    SDL_free(buf);
    return 0;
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
        SDL_Thread *t = g_pack_n && SDL_GetSystemRAM() >= WARM_RAM ? SDL_CreateThread(warm, "hd files", NULL) : NULL;
        if (t)
            SDL_DetachThread(t);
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
    SDL_memcpy(copy, src, (size_t)w * h * 2);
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
    if (SDL_memcmp(g_lut, lut, sizeof g_lut) != 0) {
        SDL_memcpy(g_lut, lut, sizeof g_lut);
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
    } else if ((px = malloc((size_t)c->w * (size_t)c->h * 5)) != NULL) {
        for (int y = 0; y < c->h; y++)
            SDL_memcpy(px + (size_t)y * (size_t)c->w, (uint8_t *)c->pixels + (size_t)y * (size_t)c->pitch, (size_t)c->w * 4);
        plat_hd_halve(px, w, h);
    }
    SDL_DestroySurface(c);
    return px;
}

/* ---- the frame ---- */

static uint32_t *g_hd_frame;
static size_t g_hd_frame_size; /* in pixels */
static uint64_t g_frames, g_repaired, g_pixels;

static struct {
    const uint32_t *frame, *lut;
    const uint8_t *bits;
    size_t pitch;
    Twin *t;
    uint32_t w, h;
    int fading;
    struct {
        uint32_t n, x0, y0, x1, y1;
    } fixed[STRIPS]; /* pixels repaired, and their bounds */
} g_c;

static inline uint32_t shown_px(uint8_t c, uint32_t rgb, const uint32_t *lut, int fading)
{
    return !(rgb >> 24) ? lut[c] : fading ? fade_px(rgb) : rgb & 0xffffff;
}

#if defined __i386__ || defined __x86_64__
/* the pixels of a row from x on, four at once, while the twin agrees with the picture and
 * they are all a replacement's or all the picture's own: where it stopped (the caller does
 * one pixel itself, then tries again). No fade; r0, r1 the colour layer's rows */
__attribute__((target("sse2")))
static uint32_t compose_run(uint32_t x, uint32_t w, const uint8_t *s, const uint32_t *f, const uint32_t *lut,
                            const uint8_t *h0, const uint8_t *h1, const uint32_t *r0, const uint32_t *r1,
                            uint32_t *d0, uint32_t *d1)
{
    const __m128i rgb = _mm_set1_epi32(0xffffff), zero = _mm_setzero_si128();
    for (; x + 4 <= w; x += 4) {
        /* the indices: each twice in both rows, as the picture's */
        __m128i c = _mm_cvtsi32_si128((int)((uint32_t)s[x] | (uint32_t)s[x + 1] << 8 | (uint32_t)s[x + 2] << 16 |
                                            (uint32_t)s[x + 3] << 24));
        c = _mm_unpacklo_epi8(c, c);
        const __m128i i0 = _mm_loadl_epi64((const __m128i *)(h0 + 2 * x));
        const __m128i i1 = _mm_loadl_epi64((const __m128i *)(h1 + 2 * x));
        const int e0 = _mm_movemask_epi8(_mm_cmpeq_epi8(c, i0)) & 255;
        if ((e0 & 0x55) != 0x55)
            return x;
        const __m128i a = _mm_loadu_si128((const __m128i *)(r0 + 2 * x)), b = _mm_loadu_si128((const __m128i *)(r0 + 2 * x + 4));
        const __m128i g = _mm_loadu_si128((const __m128i *)(r1 + 2 * x)), h = _mm_loadu_si128((const __m128i *)(r1 + 2 * x + 4));
        const __m128i any = _mm_or_si128(_mm_or_si128(a, b), _mm_or_si128(g, h));
        const __m128i all = _mm_and_si128(_mm_and_si128(a, b), _mm_and_si128(g, h));
        if (_mm_movemask_epi8(_mm_cmpeq_epi32(any, zero)) == 0xffff) { /* no replacement: the picture's */
            if (e0 != 255 || (_mm_movemask_epi8(_mm_cmpeq_epi8(c, i1)) & 255) != 255)
                return x;
            const __m128i v = _mm_loadu_si128((const __m128i *)(f + x));
            const __m128i l = _mm_unpacklo_epi32(v, v), u = _mm_unpackhi_epi32(v, v);
            _mm_storeu_si128((__m128i *)(d0 + 2 * x), l), _mm_storeu_si128((__m128i *)(d0 + 2 * x + 4), u);
            _mm_storeu_si128((__m128i *)(d1 + 2 * x), l), _mm_storeu_si128((__m128i *)(d1 + 2 * x + 4), u);
            continue;
        }
        /* a replacement's everywhere (top bytes 255), and the picture as the palette has it */
        if (_mm_movemask_epi8(_mm_cmpeq_epi32(_mm_or_si128(all, rgb), _mm_set1_epi32(-1))) != 0xffff ||
            f[x] != lut[s[x]] || f[x + 1] != lut[s[x + 1]] || f[x + 2] != lut[s[x + 2]] || f[x + 3] != lut[s[x + 3]])
            return x;
        _mm_storeu_si128((__m128i *)(d0 + 2 * x), _mm_and_si128(a, rgb));
        _mm_storeu_si128((__m128i *)(d0 + 2 * x + 4), _mm_and_si128(b, rgb));
        _mm_storeu_si128((__m128i *)(d1 + 2 * x), _mm_and_si128(g, rgb));
        _mm_storeu_si128((__m128i *)(d1 + 2 * x + 4), _mm_and_si128(h, rgb));
    }
    return x;
}
#define COMPOSE_RUN 1
#endif

/* a strip of the frame at 1x */
static void compose_strip1(int part)
{
    const uint32_t *lut = g_c.lut;
    Twin *t = g_c.t;
    const uint32_t w = g_c.w, ya = g_c.h * (uint32_t)part / STRIPS, yb = g_c.h * ((uint32_t)part + 1) / STRIPS;
    uint32_t n = 0, bx0 = w, by0 = g_c.h, bx1 = 0, by1 = 0;
    for (uint32_t y = ya; y < yb; y++) {
        const uint8_t *s = g_c.bits + (size_t)y * g_c.pitch;
        const uint32_t *f = g_c.frame + (size_t)y * w;
        uint8_t *hd = t->hd + (size_t)y * (size_t)t->pitch;
        uint32_t *r = t->rgb ? t->rgb + (size_t)y * (size_t)t->pitch : NULL, *d = g_hd_frame + (size_t)y * w;
        for (uint32_t x = 0; (x += same_bytes(s + x, hd + x, w - x)) < w; x++) {
            hd[x] = s[x]; /* written by something not replayed */
            if (r)
                r[x] = 0;
            n++;
            bx0 = x < bx0 ? x : bx0, bx1 = x > bx1 ? x : bx1, by0 = y < by0 ? y : by0, by1 = y;
        }
        if (!r) {
            SDL_memcpy(d, f, 4 * (size_t)w);
            continue;
        }
        for (uint32_t x = 0; x < w; x++) /* a replacement's colours, but under the borders and the overlay */
            d[x] = r[x] >> 24 && f[x] == lut[s[x]] ? g_c.fading ? fade_px(r[x]) : r[x] & 0xffffff : f[x];
    }
    g_c.fixed[part].n = n, g_c.fixed[part].x0 = bx0, g_c.fixed[part].x1 = bx1;
    g_c.fixed[part].y0 = by0, g_c.fixed[part].y1 = by1;
}

/* and at 2x */
static void compose_strip(int part)
{
    const uint32_t *lut = g_c.lut;
    Twin *t = g_c.t;
    const uint32_t w = g_c.w, ya = g_c.h * (uint32_t)part / STRIPS, yb = g_c.h * ((uint32_t)part + 1) / STRIPS;
    const size_t hp = 2 * (size_t)t->pitch, fw = 2 * (size_t)w;
    const int fading = g_c.fading;
    uint32_t n = 0, bx0 = w, by0 = g_c.h, bx1 = 0, by1 = 0;
    for (uint32_t y = ya; y < yb; y++) {
        const uint8_t *s = g_c.bits + (size_t)y * g_c.pitch;
        const uint32_t *f = g_c.frame + (size_t)y * w;
        uint8_t *h0 = t->hd + 2 * (size_t)y * hp, *h1 = h0 + hp;
        uint32_t *r0 = t->rgb ? t->rgb + 2 * (size_t)y * hp : NULL, *r1 = r0 ? r0 + hp : NULL;
        uint32_t *d0 = g_hd_frame + 2 * (size_t)y * fw, *d1 = d0 + fw;
        for (uint32_t x = 0, tried = 0; x < w; x++) {
#ifdef COMPOSE_RUN
            if (r0 && !fading && x >= tried) {
                const uint32_t to = compose_run(x, w, s, f, lut, h0, h1, r0, r1, d0, d1);
                x = to;
                tried = x + 4; /* (these four one by one) */
                if (x == w)
                    break;
            }
#endif
            const uint8_t c = s[x];
            if (h0[2 * x] != c) { /* written by something not replayed */
                h0[2 * x] = h0[2 * x + 1] = h1[2 * x] = h1[2 * x + 1] = c;
                if (r0)
                    r0[2 * x] = r0[2 * x + 1] = r1[2 * x] = r1[2 * x + 1] = 0;
                n++;
                bx0 = x < bx0 ? x : bx0, bx1 = x > bx1 ? x : bx1, by0 = y < by0 ? y : by0, by1 = y;
            }
            uint32_t q0, q1, q2, q3;
            if (f[x] != lut[c]) { /* the borders or the overlay */
                q0 = q1 = q2 = q3 = f[x];
            } else if (r0) { /* a replacement's colours, or the index's */
                q0 = shown_px(h0[2 * x], r0[2 * x], lut, fading);
                q1 = shown_px(h0[2 * x + 1], r0[2 * x + 1], lut, fading);
                q2 = shown_px(h1[2 * x], r1[2 * x], lut, fading);
                q3 = shown_px(h1[2 * x + 1], r1[2 * x + 1], lut, fading);
            } else {
                q0 = lut[h0[2 * x]], q1 = lut[h0[2 * x + 1]], q2 = lut[h1[2 * x]], q3 = lut[h1[2 * x + 1]];
            }
            d0[2 * x] = q0, d0[2 * x + 1] = q1, d1[2 * x] = q2, d1[2 * x + 1] = q3;
        }
    }
    g_c.fixed[part].n = n, g_c.fixed[part].x0 = bx0, g_c.fixed[part].x1 = bx1;
    g_c.fixed[part].y0 = by0, g_c.fixed[part].y1 = by1;
}

/* The shown frame from the front's twin, at `scale` times the picture's size (2, or 1 for a
 * screen without room for more): `frame` is the 8-bit picture as shown (w x h, after the
 * palette, the borders and the overlay), `bits` the front's indices, `lut` its palette. A
 * pixel the twin disagrees with, or that the picture changed after the palette, comes from
 * `frame`; the twin is mended to match. NULL: no twin. */
const uint32_t *hd_compose(const uint32_t *frame, const uint8_t *bits, int32_t pitch, uint32_t w, uint32_t h,
                           const uint32_t *lut, uint32_t scale)
{
    set_scale(scale);
    plat_hd_flush();
    Twin *t = NULL;
    for (int i = 0; i < g_twin_n; i++)
        if (g_twins[i].bits == bits && g_twins[i].w == w && g_twins[i].h == h)
            t = &g_twins[i];
    if (!t || !lut)
        return NULL;
    const size_t size = (size_t)w * h * g_s * g_s;
    if (size > g_hd_frame_size) {
        uint32_t *p = realloc(g_hd_frame, size * 4);
        if (!p)
            return NULL;
        g_hd_frame = p;
        g_hd_frame_size = size;
    }
    g_c.frame = frame, g_c.lut = lut, g_c.bits = bits, g_c.pitch = (size_t)pitch;
    g_c.t = t, g_c.w = w, g_c.h = h;
    g_c.fading = palette_frame(lut);
    hd_parallel(g_s == 1 ? compose_strip1 : compose_strip, STRIPS);
    uint64_t repaired = 0;
    uint32_t bx0 = w, by0 = h, bx1 = 0, by1 = 0; /* the repaired pixels' bounds */
    for (int i = 0; i < STRIPS; i++) {
        if (!g_c.fixed[i].n)
            continue;
        repaired += g_c.fixed[i].n;
        bx0 = g_c.fixed[i].x0 < bx0 ? g_c.fixed[i].x0 : bx0, bx1 = g_c.fixed[i].x1 > bx1 ? g_c.fixed[i].x1 : bx1;
        by0 = g_c.fixed[i].y0 < by0 ? g_c.fixed[i].y0 : by0, by1 = g_c.fixed[i].y1 > by1 ? g_c.fixed[i].y1 : by1;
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

