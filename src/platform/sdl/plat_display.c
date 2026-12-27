/* The platform layer on SDL3: the display (../platform.h, subsystem 6). DirectDraw's model
 * kept in memory: a display with a mode, a flip chain of surfaces whose memory rotates on a
 * flip (as DirectDraw's does), offscreen surfaces, palettes. The front surface is shown in
 * the window through its palette (8 bits) or as RGB 5-6-5 (16 bits), scaled to the window
 * with black borders. Before the display takes the screen, and after it gives it back, the
 * window shows the desktop's own picture, which the window's GDI fills draw into.
 *
 * The answers follow what DirectDraw and GDI give under Wine on the test display (traced
 * with tools/plattrace.py): a 640x480 desktop at 32 bits; in a display mode, the screen's
 * caps are the mode's; realizing a GDI palette changes nothing (0); the system palette is
 * Windows' 20 static colours. Surfaces are never lost. */
#include "sdl_internal.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* the desktop is the size of the game's video mode (VideoMode in Dominion.ini), as the Wine
 * set-up made its virtual desktop: the engine takes the screen's size from the desktop */
#define DESKTOP_W desktop_w()
#define DESKTOP_H desktop_h()
#define DESKTOP_DEPTH 32
#define VIDEO_MEMORY 0x4ffb5000u /* what Wine reports */
#define DDERR_INVALIDRECT ((PlatDdResult)0x88760096)
#define DDERR_INVALIDPARAMS ((PlatDdResult)0x80070057)
#define DDERR_GENERIC ((PlatDdResult)0x80004005)
#define DDERR_NOTFOUND ((PlatDdResult)0x887600ff)

struct PlatDisplay {
    int refs;
    PlatWindow window;
    uint32_t flags;          /* the cooperative level */
    uint32_t w, h, depth;    /* the mode; 0: the desktop's */
    PlatSurface primary;
};

struct PlatSurface {
    int refs;
    PlatDisplay display;
    uint32_t w, h, depth;
    int32_t pitch;
    uint8_t *bits;
    int primary;              /* the front of the screen's chain */
    PlatSurface chain[3];     /* the front's: itself and its back buffers, in flip order */
    int chain_n;
    PlatSurface front;        /* a back buffer's front */
    uint8_t *gdi_bits;        /* the front's own memory: the desktop's (FlipToGDISurface) */
    PlatPalette palette;
};

struct PlatPalette {
    int refs;
    PlatColor colors[256];
};

struct PlatWinPalette {
    PlatColor colors[256];
    uint32_t count;
};

static PlatDisplay g_display;         /* the one with the screen (exclusive) */
static uint32_t *g_desktop;           /* the desktop's picture, 0x00rrggbb */
static uint32_t g_desktop_w, g_desktop_h;
static uint32_t *g_frame;             /* the picture shown, at the screen's size */
static PlatOverlayFn g_overlay;       /* (ours) the map editor's panel */
static struct {
    int x, y;
    uint32_t rgb;
    char text[96];
} g_otext[64];
static int g_otext_n;
static size_t g_frame_size;
static int g_dirty;
static uint64_t g_last_present;

/* ---- the screen ---- */

static void desktop_init(void)
{
    if (g_desktop)
        return;
    if (plat_game_size(&g_desktop_w, &g_desktop_h))
        ;
    else switch (plat_ini_int("Dominion", "VideoMode", 640, "Dominion.ini")) {
    case 800: g_desktop_w = 800, g_desktop_h = 600; break;
    case 1024: g_desktop_w = 1024, g_desktop_h = 768; break;
    case 1280: g_desktop_w = 1280, g_desktop_h = 1024; break;
    default: g_desktop_w = 640, g_desktop_h = 480;
    }
    g_desktop = calloc((size_t)g_desktop_w * g_desktop_h, 4);
    if (!g_desktop) { /* (the smallest, then) */
        g_desktop_w = 640, g_desktop_h = 480;
        static uint32_t small[640 * 480];
        g_desktop = small;
    }
}

/* free sizes: the battle at any size (a multiple of 4 wide, at least 640x480). Fixed when
 * the game starts; "screen" is the display's own size */
int plat_game_size(uint32_t *w, uint32_t *h)
{
    static int known;
    static uint32_t gw, gh;
    if (!known) {
        known = 1;
        char v[32];
        plat_ini_string("Remastered", "Resolution", "screen", v, sizeof v, "Dominion.ini");
        int a = 0, b = 0;
        if (!SDL_strcasecmp(v, "screen")) {
            sdl_video_init();
            const SDL_DisplayMode *m = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
            if (m)
                a = m->w, b = m->h;
        } else if (SDL_sscanf(v, "%dx%d", &a, &b) != 2) {
            a = b = 0;
        }
        if (a > 0 && b > 0) {
            /* [Remastered] Zoom: screen pixels per game pixel (1, 1.5, 2); auto: the most
             * that leaves the battle at least 900 rows, so the 1998 sprites stay a sensible
             * size on large screens. The picture is scaled up to the screen when shown */
            char z[16];
            plat_ini_string("Remastered", "Zoom", "auto", z, sizeof z, "Dominion.ini");
            int z2 = 2; /* the zoom times 2 */
            if (!SDL_strcasecmp(z, "auto")) {
                z2 = b * 2 / 4 >= 900 ? 4 : b * 2 / 3 >= 900 ? 3 : 2;
            } else {
                double f = SDL_atof(z);
                z2 = f >= 2 ? 4 : f >= 1.5 ? 3 : 2;
            }
            a = a * 2 / z2, b = b * 2 / z2;
            if (a > 4096) a = 4096;
            if (b > 4096) b = 4096;
            if (a < 640) a = 640;
            if (b < 480) b = 480;
            gw = (uint32_t)a & ~3u, gh = (uint32_t)b;
        }
    }
    if (!gw)
        return 0;
    *w = gw, *h = gh;
    return 1;
}

static uint32_t g_art_w, g_art_h;
static int g_art_only;

void plat_set_art_only(int on) { g_art_only = on; }

void plat_set_layout(uint32_t art_w, uint32_t art_h) { g_art_w = art_w, g_art_h = art_h; }

int plat_layout(uint32_t *art_w, uint32_t *art_h)
{
    if (!g_art_w)
        return 0;
    *art_w = g_art_w, *art_h = g_art_h;
    return 1;
}

static uint32_t desktop_w(void) { desktop_init(); return g_desktop_w; }
static uint32_t desktop_h(void) { desktop_init(); return g_desktop_h; }

void sdl_screen_mode(uint32_t *w, uint32_t *h, uint32_t *depth)
{
    if (g_display && g_display->w) {
        *w = g_display->w, *h = g_display->h, *depth = g_display->depth;
    } else {
        *w = DESKTOP_W, *h = DESKTOP_H, *depth = DESKTOP_DEPTH;
    }
}

int sdl_display_exclusive(void) { return g_display && (g_display->flags & PLAT_DD_EXCLUSIVE) && g_display->primary; }

int32_t plat_screen_width(void)
{
    uint32_t w, h, d;
    sdl_screen_mode(&w, &h, &d);
    return (int32_t)w;
}

int32_t plat_screen_height(void)
{
    uint32_t w, h, d;
    sdl_screen_mode(&w, &h, &d);
    return (int32_t)h;
}

int32_t plat_screen_caps(int what)
{
    uint32_t w, h, d;
    sdl_screen_mode(&w, &h, &d);
    switch (what) {
    case PLAT_CAPS_WIDTH: return (int32_t)w;
    case PLAT_CAPS_HEIGHT: return (int32_t)h;
    case PLAT_CAPS_DEPTH: return (int32_t)d;
    case PLAT_CAPS_PLANES: return 1;
    case PLAT_CAPS_PALETTE_SIZE: return d <= 8 ? 256 : 0;
    case PLAT_CAPS_COLORS: return d <= 8 ? 20 : -1;
    default: return 0;
    }
}

/* Windows' 20 static colours, the first and last ten of a palette */
static const PlatColor g_static[20] = {
    {0x00, 0x00, 0x00, 0}, {0x80, 0x00, 0x00, 0}, {0x00, 0x80, 0x00, 0}, {0x80, 0x80, 0x00, 0}, {0x00, 0x00, 0x80, 0},
    {0x80, 0x00, 0x80, 0}, {0x00, 0x80, 0x80, 0}, {0xc0, 0xc0, 0xc0, 0}, {0xc0, 0xdc, 0xc0, 0}, {0xa6, 0xca, 0xf0, 0},
    {0xff, 0xfb, 0xf0, 0}, {0xa0, 0xa0, 0xa4, 0}, {0x80, 0x80, 0x80, 0}, {0xff, 0x00, 0x00, 0}, {0x00, 0xff, 0x00, 0},
    {0xff, 0xff, 0x00, 0}, {0x00, 0x00, 0xff, 0}, {0xff, 0x00, 0xff, 0}, {0x00, 0xff, 0xff, 0}, {0xff, 0xff, 0xff, 0}};

void plat_system_palette(uint32_t first, uint32_t n, PlatColor *out)
{
    for (uint32_t i = 0; i < n && first + i < 256; i++) {
        uint32_t e = first + i;
        out[i] = e < 10 ? g_static[e] : e >= 246 ? g_static[e - 236] : (PlatColor){0, 0, 0, 0};
    }
}

void plat_system_palette_static(int keep) { (void)keep; }

void plat_default_palette(uint32_t first, uint32_t n, PlatColor *out)
{
    for (uint32_t i = 0; i < n && first + i < 20; i++)
        out[i] = g_static[first + i];
}

/* ---- the display ---- */

PlatDisplay plat_display_open(void)
{
    PlatDisplay d = calloc(1, sizeof *d);
    if (d)
        d->refs = 1;
    return d;
}

void plat_display_close(PlatDisplay d)
{
    if (!d || --d->refs)
        return;
    if (g_display == d) {
        g_display = NULL;
        sdl_present(1);
    }
    free(d);
}

PlatDdResult plat_display_cooperate(PlatDisplay d, PlatWindow w, uint32_t flags)
{
    if ((flags & PLAT_DD_EXCLUSIVE) && g_display && g_display != d)
        return PLAT_DD_EXCLUSIVE_SET;
    d->window = w;
    d->flags = flags;
    if (flags & PLAT_DD_EXCLUSIVE)
        g_display = d;
    else if (g_display == d && !d->w)
        g_display = NULL;
    return PLAT_DD_OK;
}

PlatDdResult plat_display_modes(PlatDisplay d, PlatModeFn fn, void *ctx)
{
    (void)d;
    static const uint16_t sizes[][2] = {{320, 200}, {320, 240}, {400, 300}, {512, 384}, {640, 400}, {640, 480},
                                        {800, 600}, {1024, 768}, {1152, 864}, {1280, 960}, {1280, 1024}, {1600, 1200}};
    static const uint8_t depths[] = {8, 16, 32};
    for (unsigned k = 0; k < sizeof depths; k++)
        for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; i++)
            fn(ctx, sizes[i][0], sizes[i][1], depths[k]);
    return PLAT_DD_OK;
}

PlatDdResult plat_display_set_mode(PlatDisplay d, uint32_t w, uint32_t h, uint32_t depth)
{
    if (!(d->flags & PLAT_DD_EXCLUSIVE))
        return PLAT_DD_NO_EXCLUSIVE;
    if (!w || !h || w > 4096 || h > 4096 || (depth != 8 && depth != 16 && depth != 32))
        return DDERR_INVALIDPARAMS;
    d->w = w, d->h = h, d->depth = depth;
    g_display = d;
    sdl_present(1);
    return PLAT_DD_OK;
}

PlatDdResult plat_display_restore_mode(PlatDisplay d)
{
    d->w = d->h = d->depth = 0;
    sdl_present(1);
    return PLAT_DD_OK;
}

uint32_t plat_display_video_memory(PlatDisplay d)
{
    (void)d;
    return VIDEO_MEMORY;
}

PlatDdResult plat_display_free_video_memory(PlatDisplay d, uint32_t *total, uint32_t *free_)
{
    (void)d;
    *total = *free_ = VIDEO_MEMORY;
    return PLAT_DD_OK;
}

/* FlipToGDISurface: the chain flips until the desktop's own memory is in front */
void plat_display_show_desktop(PlatDisplay d)
{
    PlatSurface f = d->primary;
    if (!f)
        return;
    for (int i = 0; i < f->chain_n && f->bits != f->gdi_bits; i++)
        plat_surface_flip(f, 0);
}

/* ---- surfaces ---- */

static PlatSurface surface_new(PlatDisplay d, uint32_t w, uint32_t h, uint32_t depth)
{
    PlatSurface s = calloc(1, sizeof *s);
    if (!s)
        return NULL;
    s->refs = 1;
    s->display = d;
    s->w = w, s->h = h, s->depth = depth;
    s->pitch = (int32_t)(((w * (depth / 8)) + 3) & ~3u);
    s->bits = calloc((size_t)s->pitch * h, 1);
    if (!s->bits) {
        free(s);
        return NULL;
    }
    if (depth == 8)
        plat_hd_register(s->bits, s->pitch, w, h); /* (ours) the HD renderer's twin */
    return s;
}

static void surface_free(PlatSurface s)
{
    if (s->palette)
        plat_palette_release(s->palette);
    plat_hd_unregister(s->bits);
    free(s->bits);
    free(s);
}

PlatDdResult plat_surface_primary(PlatDisplay d, uint32_t back, PlatSurface *out, int32_t *pitch)
{
    *out = NULL;
    if (!(d->flags & PLAT_DD_EXCLUSIVE) && back)
        return PLAT_DD_NO_EXCLUSIVE;
    if (back > 2)
        return DDERR_INVALIDPARAMS;
    uint32_t w, h, depth;
    sdl_screen_mode(&w, &h, &depth);
    if (d != g_display || !d->w) /* a primary of the desktop */
        w = DESKTOP_W, h = DESKTOP_H, depth = DESKTOP_DEPTH;
    PlatSurface f = surface_new(d, w, h, depth);
    if (!f)
        return DDERR_GENERIC;
    f->primary = 1;
    f->gdi_bits = f->bits;
    f->chain[0] = f;
    f->chain_n = 1;
    for (uint32_t i = 0; i < back; i++) {
        PlatSurface b = surface_new(d, w, h, depth);
        if (!b)
            break;
        b->front = f;
        f->chain[f->chain_n++] = b;
    }
    d->primary = f;
    *out = f;
    if (pitch)
        *pitch = 0; /* (CreateSurface doesn't fill in the pitch: what the caller had, 0) */
    sdl_present(1);
    return PLAT_DD_OK;
}

/* the back buffer (GetAttachedSurface adds a reference) */
PlatSurface plat_surface_back(PlatSurface front)
{
    if (!front || front->chain_n < 2)
        return NULL;
    front->chain[1]->refs++;
    return front->chain[1];
}

/* the first attached surface (EnumAttachedSurfaces hands it over with a reference) */
PlatSurface plat_surface_attached(PlatSurface front) { return plat_surface_back(front); }

PlatDdResult plat_surface_create(PlatDisplay d, uint32_t w, uint32_t h, uint32_t where, PlatSurface *out)
{
    (void)where;
    uint32_t mw, mh, depth;
    sdl_screen_mode(&mw, &mh, &depth);
    if (!w || !h)
        return DDERR_INVALIDPARAMS;
    *out = surface_new(d, w, h, depth);
    return *out ? PLAT_DD_OK : DDERR_GENERIC;
}

uint32_t plat_surface_release(PlatSurface s)
{
    if (!s)
        return 0;
    if (--s->refs > 0)
        return (uint32_t)s->refs;
    if (s->front) /* a back buffer goes with its front */
        return 0;
    if (s->primary) {
        for (int i = 1; i < s->chain_n; i++)
            surface_free(s->chain[i]);
        if (s->display && s->display->primary == s)
            s->display->primary = NULL;
        surface_free(s);
        sdl_present(1);
        return 0;
    }
    surface_free(s);
    return 0;
}

static int is_front(PlatSurface s) { return s->primary && s->display == g_display; }

PlatDdResult plat_surface_lock(PlatSurface s, PlatLock *l)
{
    l->bits = s->bits;
    l->pitch = s->pitch;
    l->w = s->w;
    l->h = s->h;
    l->depth = s->depth;
    l->rmask = s->depth == 16 ? 0xf800 : s->depth == 32 ? 0xff0000 : 0;
    l->gmask = s->depth == 16 ? 0x07e0 : s->depth == 32 ? 0x00ff00 : 0;
    l->bmask = s->depth == 16 ? 0x001f : s->depth == 32 ? 0x0000ff : 0;
    return PLAT_DD_OK;
}

PlatDdResult plat_surface_unlock(PlatSurface s)
{
    if (is_front(s))
        g_dirty = 1;
    return PLAT_DD_OK;
}

/* the rectangle within the surface: 0 if it isn't */
static int clip(PlatSurface s, const PlatRect *r, PlatRect *out)
{
    *out = r ? *r : (PlatRect){0, 0, (int32_t)s->w, (int32_t)s->h};
    return out->left >= 0 && out->top >= 0 && out->right <= (int32_t)s->w && out->bottom <= (int32_t)s->h &&
           out->left <= out->right && out->top <= out->bottom;
}

PlatDdResult plat_surface_fill(PlatSurface s, const PlatRect *r, uint32_t color)
{
    PlatRect c;
    if (!clip(s, r, &c))
        return DDERR_INVALIDRECT;
    uint32_t bpp = s->depth / 8;
    for (int32_t y = c.top; y < c.bottom; y++) {
        uint8_t *p = s->bits + (size_t)y * (size_t)s->pitch + (size_t)c.left * bpp;
        for (int32_t x = c.left; x < c.right; x++, p += bpp) {
            if (bpp == 1)
                *p = (uint8_t)color;
            else if (bpp == 2)
                *(uint16_t *)p = (uint16_t)color;
            else
                *(uint32_t *)p = color;
        }
    }
    if (s->depth == 8)
        hd_fill(s->bits, c.left, c.top, c.right - c.left, c.bottom - c.top, (uint8_t)color);
    if (is_front(s))
        g_dirty = 1;
    return PLAT_DD_OK;
}

PlatDdResult plat_surface_copy(PlatSurface dst, uint32_t x, uint32_t y, PlatSurface src, const PlatRect *r, int wait)
{
    (void)wait;
    PlatRect c;
    if (!clip(src, r, &c))
        return DDERR_INVALIDRECT;
    uint32_t w = (uint32_t)(c.right - c.left), h = (uint32_t)(c.bottom - c.top);
    if (x + w > dst->w || y + h > dst->h || src->depth != dst->depth)
        return DDERR_INVALIDRECT;
    uint32_t bpp = src->depth / 8;
    for (uint32_t i = 0; i < h; i++)
        memmove(dst->bits + (size_t)(y + i) * (size_t)dst->pitch + (size_t)x * bpp,
                src->bits + (size_t)(c.top + (int32_t)i) * (size_t)src->pitch + (size_t)c.left * bpp, (size_t)w * bpp);
    if (bpp == 1)
        hd_copy(dst->bits, (int32_t)x, (int32_t)y, src->bits, c.left, c.top, (int32_t)w, (int32_t)h);
    if (is_front(dst))
        g_dirty = 1;
    return PLAT_DD_OK;
}

/* A flip happens at the display's next refresh, 60 times a second: as with DirectDraw on a
 * real screen, the frames can't come faster (the engine's real-time timers and the game's
 * frames keep their pace). With $DOMINION_NO_VSYNC set they come as fast as they can, as
 * under Wine on a hidden X display, where the tests' reference runs are made. */
int sdl_no_vsync(void)
{
    static int no = -1;
    if (no < 0)
        no = SDL_getenv("DOMINION_NO_VSYNC") != NULL;
    return no;
}

static void wait_refresh(void)
{
    static uint64_t last;
    if (sdl_no_vsync())
        return;
    const uint64_t period = 1000000000ull / 60;
    uint64_t now = SDL_GetTicksNS();
    if (last && now - last < period) {
        SDL_DelayPrecise(period - (now - last));
        now = SDL_GetTicksNS();
    }
    last = now;
}

/* the memory moves one along the chain: the front shows what the back held */
PlatDdResult plat_surface_flip(PlatSurface front, int wait)
{
    (void)wait;
    if (!front->primary || front->chain_n < 2)
        return DDERR_NOTFOUND;
    wait_refresh();
    uint8_t *first = front->chain[0]->bits;
    for (int i = 0; i < front->chain_n - 1; i++)
        front->chain[i]->bits = front->chain[i + 1]->bits;
    front->chain[front->chain_n - 1]->bits = first;
    if (is_front(front))
        sdl_present(1);
    return PLAT_DD_OK;
}

PlatDdResult plat_surface_can_flip(PlatSurface s) { (void)s; return PLAT_DD_OK; }
PlatDdResult plat_surface_copied(PlatSurface s) { (void)s; return PLAT_DD_OK; }
PlatDdResult plat_surface_lost(PlatSurface s) { (void)s; return PLAT_DD_OK; }
PlatDdResult plat_surface_restore(PlatSurface s) { (void)s; return PLAT_DD_OK; }

PlatDdResult plat_surface_set_palette(PlatSurface s, PlatPalette p)
{
    if (p)
        p->refs++;
    if (s->palette)
        plat_palette_release(s->palette);
    s->palette = p;
    if (is_front(s))
        g_dirty = 1;
    return PLAT_DD_OK;
}

/* ---- palettes ---- */

PlatDdResult plat_palette_create(PlatDisplay d, int all256, const PlatColor *colors, PlatPalette *out)
{
    (void)d, (void)all256;
    PlatPalette p = calloc(1, sizeof *p);
    if (!p)
        return DDERR_GENERIC;
    p->refs = 1;
    memcpy(p->colors, colors, sizeof p->colors);
    *out = p;
    return PLAT_DD_OK;
}

PlatDdResult plat_palette_set(PlatPalette p, uint32_t first, uint32_t n, const PlatColor *colors)
{
    if (first >= 256)
        return DDERR_INVALIDPARAMS;
    if (n > 256 - first)
        n = 256 - first;
    memcpy(p->colors + first, colors, n * sizeof *colors);
    if (g_display && g_display->primary && g_display->primary->palette == p)
        g_dirty = 1;
    return PLAT_DD_OK;
}

void plat_palette_release(PlatPalette p)
{
    if (p && --p->refs <= 0)
        free(p);
}

/* ---- the window's GDI palette: objects only (realizing it changes nothing, as under Wine) ---- */

PlatWinPalette plat_win_palette_create(const void *log)
{
    const uint16_t *head = log;
    PlatWinPalette p = calloc(1, sizeof *p);
    if (!p)
        return NULL;
    p->count = head[1] > 256 ? 256 : head[1];
    memcpy(p->colors, head + 2, p->count * sizeof *p->colors);
    return p;
}

void plat_win_palette_delete(PlatWinPalette p) { free(p); }

void plat_win_palette_animate(PlatWinPalette p, uint32_t first, uint32_t n, const PlatColor *colors)
{
    for (uint32_t i = 0; i < n && first + i < p->count; i++)
        p->colors[first + i] = colors[i];
}

uint32_t plat_window_realize(PlatWindow w, PlatWinPalette p, int background)
{
    (void)w, (void)p, (void)background;
    return 0;
}

/* ---- the window's drawing (GDI): into the screen's picture ---- */

void plat_window_set_origin(PlatWindow w, int32_t x, int32_t y) { w->origin = (PlatPoint){x, y}; }
void plat_window_get_origin(PlatWindow w, PlatPoint *p) { *p = w->origin; }

void plat_window_to_logical(PlatWindow w, PlatPoint *p)
{
    p->x -= w->origin.x;
    p->y -= w->origin.y;
}

static PlatColor front_color(uint32_t i)
{
    PlatSurface f = g_display ? g_display->primary : NULL;
    if (f && f->palette)
        return f->palette->colors[i & 0xff];
    return i < 10 ? g_static[i] : i >= 246 && i < 256 ? g_static[i - 236] : (PlatColor){0, 0, 0, 0};
}

/* a COLORREF in the front surface's terms: the nearest palette entry (8 bits), or 5-6-5 */
static uint32_t pixel_of(uint32_t colorref, uint32_t depth)
{
    uint32_t r, g, b;
    if ((colorref >> 24) == 1) { /* PALETTEINDEX */
        if (depth == 8)
            return colorref & 0xff;
        PlatColor c = front_color(colorref & 0xff);
        r = c.r, g = c.g, b = c.b;
    } else {
        r = colorref & 0xff, g = (colorref >> 8) & 0xff, b = (colorref >> 16) & 0xff;
    }
    if (depth == 16)
        return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
    if (depth == 32)
        return r << 16 | g << 8 | b;
    uint32_t best = 0, best_d = 0xffffffffu;
    for (uint32_t i = 0; i < 256; i++) {
        PlatColor c = front_color(i);
        int dr = (int)c.r - (int)r, dg = (int)c.g - (int)g, db = (int)c.b - (int)b;
        uint32_t d2 = (uint32_t)(dr * dr + dg * dg + db * db);
        if (d2 < best_d)
            best = i, best_d = d2;
    }
    return best;
}

void sdl_screen_fill(const PlatRect *r, uint32_t colorref)
{
    if (sdl_display_exclusive()) {
        PlatSurface f = g_display->primary;
        PlatRect c = *r;
        if (c.left < 0) c.left = 0;
        if (c.top < 0) c.top = 0;
        if (c.right > (int32_t)f->w) c.right = (int32_t)f->w;
        if (c.bottom > (int32_t)f->h) c.bottom = (int32_t)f->h;
        if (c.left < c.right && c.top < c.bottom)
            plat_surface_fill(f, &c, pixel_of(colorref, f->depth));
        return;
    }
    uint32_t px = pixel_of(colorref, 32);
    for (int32_t y = r->top < 0 ? 0 : r->top; y < r->bottom && y < (int32_t)DESKTOP_H; y++)
        for (int32_t x = r->left < 0 ? 0 : r->left; x < r->right && x < (int32_t)DESKTOP_W; x++)
            g_desktop[y * DESKTOP_W + x] = px;
    g_dirty = 1;
}

void sdl_screen_scroll(int32_t dx, int32_t dy, const PlatRect *r)
{
    uint8_t *bits;
    int32_t pitch, w, h, bpp;
    if (sdl_display_exclusive()) {
        PlatSurface f = g_display->primary;
        bits = f->bits, pitch = f->pitch, w = (int32_t)f->w, h = (int32_t)f->h, bpp = (int32_t)f->depth / 8;
    } else {
        bits = (uint8_t *)g_desktop, pitch = DESKTOP_W * 4, w = DESKTOP_W, h = DESKTOP_H, bpp = 4;
    }
    PlatRect c = *r;
    if (c.left < 0) c.left = 0;
    if (c.top < 0) c.top = 0;
    if (c.right > w) c.right = w;
    if (c.bottom > h) c.bottom = h;
    /* the part of the rectangle that stays in it, moved by dx, dy */
    int32_t sx0 = c.left - (dx < 0 ? dx : 0), sx1 = c.right - (dx > 0 ? dx : 0);
    int32_t sy0 = c.top - (dy < 0 ? dy : 0), sy1 = c.bottom - (dy > 0 ? dy : 0);
    if (sx0 >= sx1 || sy0 >= sy1)
        return;
    size_t row = (size_t)(sx1 - sx0) * (size_t)bpp;
    if (dy > 0)
        for (int32_t y = sy1 - 1; y >= sy0; y--)
            memmove(bits + (size_t)(y + dy) * (size_t)pitch + (size_t)(sx0 + dx) * (size_t)bpp,
                    bits + (size_t)y * (size_t)pitch + (size_t)sx0 * (size_t)bpp, row);
    else
        for (int32_t y = sy0; y < sy1; y++)
            memmove(bits + (size_t)(y + dy) * (size_t)pitch + (size_t)(sx0 + dx) * (size_t)bpp,
                    bits + (size_t)y * (size_t)pitch + (size_t)sx0 * (size_t)bpp, row);
    g_dirty = 1;
}

void plat_window_fill(PlatWindow w, const PlatRect *r, uint32_t color)
{
    PlatRect c = {r->left + w->origin.x, r->top + w->origin.y, r->right + w->origin.x, r->bottom + w->origin.y};
    sdl_screen_fill(&c, color);
}

void plat_window_scroll(PlatWindow w, int32_t dx, int32_t dy, const PlatRect *r)
{
    PlatRect c = {r->left + w->origin.x, r->top + w->origin.y, r->right + w->origin.x, r->bottom + w->origin.y};
    sdl_screen_scroll(dx, dy, &c);
}

/* ---- showing it ---- */

void sdl_display_window_ready(void) { sdl_present(1); }

/* the picture of the screen now, as 0x00rrggbb at the screen's size */
/* what sdl_present shows: g_frame, or the HD renderer's frame at g_shown_scale times its size */
static const uint32_t *g_shown;
static uint32_t g_shown_scale = 1;

static struct {
    const uint8_t *bits;
    size_t pitch;
    const uint32_t *lut;
    uint32_t w, h;
} g_conv;
#define CONV_PARTS 16

/* some rows of the 8-bit picture through the palette into g_frame */
static void convert_rows(int part)
{
    const uint32_t *lut = g_conv.lut, w = g_conv.w;
    for (uint32_t y = g_conv.h * (uint32_t)part / CONV_PARTS; y < g_conv.h * ((uint32_t)part + 1) / CONV_PARTS; y++) {
        const uint8_t *s = g_conv.bits + (size_t)y * g_conv.pitch;
        uint32_t *d = g_frame + (size_t)y * w;
        for (uint32_t x = 0; x < w; x++)
            d[x] = lut[s[x]];
    }
}

static int compose(uint32_t *w_out, uint32_t *h_out)
{
    uint32_t w, h, depth, lut[256];
    int have_lut = 0;
    sdl_screen_mode(&w, &h, &depth);
    PlatSurface f = sdl_display_exclusive() ? g_display->primary : NULL;
    if (f) {
        w = f->w, h = f->h;
    } else {
        w = DESKTOP_W, h = DESKTOP_H;
    }
    if ((size_t)w * h > g_frame_size) {
        uint32_t *p = realloc(g_frame, (size_t)w * h * 4);
        if (!p)
            return 0;
        g_frame = p;
        g_frame_size = (size_t)w * h;
    }
    if (!f) {
        memcpy(g_frame, g_desktop, (size_t)w * h * 4);
    } else if (f->depth == 8) {
        for (int i = 0; i < 256; i++) {
            PlatColor c = f->palette ? f->palette->colors[i] : front_color((uint32_t)i);
            lut[i] = (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b;
        }
        have_lut = 1;
        g_conv.bits = f->bits, g_conv.pitch = (size_t)f->pitch, g_conv.lut = lut, g_conv.w = w, g_conv.h = h;
        if (plat_hd_on())
            hd_parallel(convert_rows, CONV_PARTS);
        else
            for (int i = 0; i < CONV_PARTS; i++)
                convert_rows(i);
    } else if (f->depth == 16) {
        for (uint32_t y = 0; y < h; y++) {
            const uint16_t *s = (const uint16_t *)(f->bits + (size_t)y * (size_t)f->pitch);
            uint32_t *d = g_frame + (size_t)y * w;
            for (uint32_t x = 0; x < w; x++) {
                uint32_t v = s[x], r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
                d[x] = (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
            }
        }
    } else {
        for (uint32_t y = 0; y < h; y++)
            memcpy(g_frame + (size_t)y * w, f->bits + (size_t)y * (size_t)f->pitch, (size_t)w * 4);
    }
    if (f && g_art_only && g_art_w && g_art_w <= w && g_art_h <= h) { /* (free sizes) */
        uint32_t x0 = (w - g_art_w) / 2, y0 = h - g_art_h;
        for (uint32_t y = 0; y < h; y++) {
            uint32_t *d = g_frame + (size_t)y * w;
            if (y < y0) {
                memset(d, 0, (size_t)w * 4);
            } else {
                memset(d, 0, (size_t)x0 * 4);
                memset(d + x0 + g_art_w, 0, (size_t)(w - x0 - g_art_w) * 4);
            }
        }
    }
    g_otext_n = 0;
    if (f && g_overlay)
        g_overlay(g_frame, w, h, g_window.origin.x, g_window.origin.y, have_lut ? lut : NULL);
    g_shown = g_frame, g_shown_scale = 1;
    if (f && have_lut && plat_hd_on()) { /* (ours) the HD renderer's frame, at 2x */
        /* at 2x, or at 1x where the screen has no room for more than that */
        int ow = 0, oh = 0;
        const int fits1 = g_window.ren && SDL_GetRenderOutputSize(g_window.ren, &ow, &oh) &&
                          (ow <= (int)w || oh <= (int)h);
        const uint32_t *hd = hd_compose(g_frame, f->bits, f->pitch, w, h, lut, fits1 ? 1 : 2);
        if (hd)
            g_shown = hd, g_shown_scale = fits1 ? 1 : 2;
    }
    *w_out = w, *h_out = h;
    return 1;
}

void plat_overlay_set(PlatOverlayFn fn)
{
    g_overlay = fn;
    g_otext_n = 0;
    g_dirty = 1;
}

void plat_overlay_text(int x, int y, uint32_t rgb, const char *text)
{
    if (g_otext_n >= (int)(sizeof g_otext / sizeof g_otext[0]))
        return;
    g_otext[g_otext_n].x = x, g_otext[g_otext_n].y = y, g_otext[g_otext_n].rgb = rgb;
    snprintf(g_otext[g_otext_n].text, sizeof g_otext[0].text, "%s", text);
    g_otext_n++;
}

void plat_overlay_dirty(void) { g_dirty = 1; }

void sdl_present(int now)
{
    struct PlatWindow *win = &g_window;
    if (!now) {
        g_dirty = 1;
        return;
    }
    g_dirty = 0;
    if (!win->exists || !win->ren)
        return;
    uint32_t w, h;
    if (!compose(&w, &h))
        return;
    const uint32_t tw = w * g_shown_scale, th = h * g_shown_scale;
    if (!win->tex || win->tex_w != (int)tw || win->tex_h != (int)th || win->log_w != (int)w || win->log_h != (int)h) {
        if (win->tex)
            SDL_DestroyTexture(win->tex);
        win->tex = SDL_CreateTexture(win->ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, (int)tw, (int)th);
        if (!win->tex)
            return;
        SDL_SetTextureScaleMode(win->tex, SDL_SCALEMODE_NEAREST);
        win->tex_w = (int)tw, win->tex_h = (int)th;
        win->log_w = (int)w, win->log_h = (int)h;
        /* scaled to fit with black borders, or by whole pixels ([Remastered] Scale=integer) */
        char scale[16];
        plat_ini_string("Remastered", "Scale", "fit", scale, sizeof scale, "Dominion.ini");
        SDL_SetRenderLogicalPresentation(win->ren, (int)w, (int)h,
                                         (scale[0] | 0x20) == 'i' ? SDL_LOGICAL_PRESENTATION_INTEGER_SCALE
                                                                  : SDL_LOGICAL_PRESENTATION_LETTERBOX);
    }
    /* an HD frame that is made smaller to fit is smoothed; else pixels stay pixels */
    int ow = 0, oh = 0;
    const int smooth = g_shown != g_frame && SDL_GetRenderOutputSize(win->ren, &ow, &oh) &&
                       (ow < (int)tw || oh < (int)th);
    SDL_SetTextureScaleMode(win->tex, smooth ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    SDL_UpdateTexture(win->tex, NULL, g_shown, (int)tw * 4);
    SDL_SetRenderDrawColor(win->ren, 0, 0, 0, 255);
    SDL_RenderClear(win->ren);
    SDL_RenderTexture(win->ren, win->tex, NULL, NULL);
    for (int i = 0; i < g_otext_n; i++) { /* (the overlay's text, in the screen's coordinates) */
        uint32_t c = g_otext[i].rgb;
        SDL_SetRenderDrawColor(win->ren, (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, 255);
        SDL_RenderDebugText(win->ren, (float)g_otext[i].x, (float)g_otext[i].y, g_otext[i].text);
    }
    SDL_RenderPresent(win->ren);
    g_last_present = SDL_GetTicksNS();
}

/* what changed on screen without a flip shows at most every 10 ms */
void sdl_present_if_due(void)
{
    if (g_dirty && SDL_GetTicksNS() - g_last_present >= 10000000u)
        sdl_present(1);
}
