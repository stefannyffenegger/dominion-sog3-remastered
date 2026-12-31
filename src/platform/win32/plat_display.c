/* The platform layer on Windows: the display (subsystem 6). Each function is the
 * DirectDraw or GDI call the modules made before. */
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include "platform.h"

_Static_assert(PLAT_DD_LOST == DDERR_SURFACELOST, "PLAT_DD_LOST");
_Static_assert(PLAT_DD_BUSY == DDERR_SURFACEBUSY, "PLAT_DD_BUSY");
_Static_assert(PLAT_DD_DRAWING == DDERR_WASSTILLDRAWING, "PLAT_DD_DRAWING");
_Static_assert(PLAT_DD_NO_EXCLUSIVE == DDERR_NOEXCLUSIVEMODE, "PLAT_DD_NO_EXCLUSIVE");
_Static_assert(PLAT_DD_EXCLUSIVE_SET == DDERR_EXCLUSIVEMODEALREADYSET, "PLAT_DD_EXCLUSIVE_SET");
_Static_assert(PLAT_DD_FULLSCREEN == DDSCL_FULLSCREEN && PLAT_DD_ALLOWREBOOT == DDSCL_ALLOWREBOOT &&
                   PLAT_DD_NORMAL == DDSCL_NORMAL && PLAT_DD_EXCLUSIVE == DDSCL_EXCLUSIVE &&
                   PLAT_DD_ALLOWMODEX == DDSCL_ALLOWMODEX,
               "PLAT_DD_* cooperative levels");
_Static_assert(PLAT_SURF_OFFSCREEN == DDSCAPS_OFFSCREENPLAIN && PLAT_SURF_VIDEO == DDSCAPS_VIDEOMEMORY &&
                   PLAT_SURF_SYSTEM == DDSCAPS_SYSTEMMEMORY,
               "PLAT_SURF_*");
_Static_assert(PLAT_COLOR_RESERVED == PC_RESERVED && PLAT_COLOR_NOCOLLAPSE == PC_NOCOLLAPSE, "PLAT_COLOR_*");
_Static_assert(sizeof(PlatColor) == sizeof(PALETTEENTRY), "PlatColor");
_Static_assert(PLAT_CAPS_WIDTH == HORZRES && PLAT_CAPS_HEIGHT == VERTRES && PLAT_CAPS_DEPTH == BITSPIXEL &&
                   PLAT_CAPS_COLORS == NUMCOLORS && PLAT_CAPS_PLANES == PLANES && PLAT_CAPS_PALETTE_SIZE == SIZEPALETTE,
               "PLAT_CAPS_*");

#define DD(d) ((IDirectDraw2 *)(d))
#define SURF(s) ((IDirectDrawSurface *)(s))
#define PAL(p) ((IDirectDrawPalette *)(p))

static void zero(void *p, size_t n)
{
    for (uint8_t *q = p; n; n--)
        *q++ = 0;
}

/* ---- the display ---- */

PlatDisplay plat_display_open(void)
{
    static const GUID iid_dd2 = {0xb3a6f3e0, 0x2b43, 0x11cf, {0xa2, 0xde, 0x00, 0xaa, 0x00, 0xb9, 0x33, 0x56}};
    IDirectDraw *dd1;
    IDirectDraw2 *dd2 = NULL;
    if (DirectDrawCreate(NULL, &dd1, NULL) != DD_OK)
        return NULL;
    if (IDirectDraw_QueryInterface(dd1, &iid_dd2, (void **)&dd2) != DD_OK)
        dd2 = NULL;
    IDirectDraw_Release(dd1);
    return (PlatDisplay)dd2;
}

void plat_display_close(PlatDisplay d) { IDirectDraw2_Release(DD(d)); }

PlatDdResult plat_display_cooperate(PlatDisplay d, PlatWindow w, uint32_t flags)
{
    return IDirectDraw2_SetCooperativeLevel(DD(d), (HWND)w, flags);
}

typedef struct {
    PlatModeFn fn;
    void *ctx;
} ModeCtx;

static HRESULT WINAPI mode_found(DDSURFACEDESC *m, void *ctx)
{
    ModeCtx *c = ctx;
    c->fn(c->ctx, m->dwWidth, m->dwHeight, m->ddpfPixelFormat.dwRGBBitCount);
    return DDENUMRET_OK;
}

PlatDdResult plat_display_modes(PlatDisplay d, PlatModeFn fn, void *ctx)
{
    ModeCtx c = {fn, ctx};
    return IDirectDraw2_EnumDisplayModes(DD(d), 0, NULL, &c, mode_found);
}

PlatDdResult plat_display_set_mode(PlatDisplay d, uint32_t w, uint32_t h, uint32_t depth)
{
    return IDirectDraw2_SetDisplayMode(DD(d), w, h, depth, 0, 0);
}

PlatDdResult plat_display_restore_mode(PlatDisplay d) { return IDirectDraw2_RestoreDisplayMode(DD(d)); }

uint32_t plat_display_video_memory(PlatDisplay d)
{
    DDCAPS hw, hel;
    zero(&hw, sizeof hw);
    hw.dwSize = 0x16c;
    zero(&hel, sizeof hel);
    hel.dwSize = 0x16c;
    IDirectDraw2_GetCaps(DD(d), &hw, &hel);
    return hw.dwVidMemTotal;
}

PlatDdResult plat_display_free_video_memory(PlatDisplay d, uint32_t *total, uint32_t *free)
{
    DDSCAPS caps;
    DWORD t, f;
    caps.dwCaps = DDSCAPS_VIDEOMEMORY;
    HRESULT r = IDirectDraw2_GetAvailableVidMem(DD(d), &caps, &t, &f);
    *total = t, *free = f;
    return r;
}

void plat_display_show_desktop(PlatDisplay d) { IDirectDraw2_FlipToGDISurface(DD(d)); }

/* ---- surfaces ---- */

PlatDdResult plat_surface_primary(PlatDisplay d, uint32_t back, PlatSurface *out, int32_t *pitch)
{
    DDSURFACEDESC desc;
    IDirectDrawSurface *s = NULL;
    zero(&desc, sizeof desc);
    desc.dwSize = sizeof desc;
    desc.dwFlags = DDSD_CAPS;
    desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    if (back) {
        desc.dwFlags |= DDSD_BACKBUFFERCOUNT;
        desc.ddsCaps.dwCaps |= DDSCAPS_FLIP | DDSCAPS_COMPLEX;
        desc.dwBackBufferCount = back;
    }
    HRESULT r = IDirectDraw2_CreateSurface(DD(d), &desc, &s, NULL);
    *out = (PlatSurface)s;
    if (pitch)
        *pitch = desc.lPitch;
    return r;
}

PlatSurface plat_surface_back(PlatSurface front)
{
    DDSCAPS caps;
    IDirectDrawSurface *s = NULL;
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    if (IDirectDrawSurface_GetAttachedSurface(SURF(front), &caps, &s) != DD_OK)
        return NULL;
    return (PlatSurface)s;
}

static HRESULT WINAPI attached_found(IDirectDrawSurface *s, DDSURFACEDESC *desc, void *ctx)
{
    (void)desc;
    IDirectDrawSurface **first = ctx;
    if (!*first)
        *first = s;
    return DDENUMRET_OK;
}

PlatSurface plat_surface_attached(PlatSurface front)
{
    IDirectDrawSurface *first = NULL;
    if (IDirectDrawSurface_EnumAttachedSurfaces(SURF(front), &first, attached_found) != DD_OK)
        return NULL;
    return (PlatSurface)first;
}

PlatDdResult plat_surface_create(PlatDisplay d, uint32_t w, uint32_t h, uint32_t where, PlatSurface *out)
{
    DDSURFACEDESC desc;
    IDirectDrawSurface *s = NULL;
    zero(&desc, sizeof desc);
    desc.dwSize = sizeof desc;
    desc.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH;
    desc.dwWidth = w;
    desc.dwHeight = h;
    desc.ddsCaps.dwCaps = where;
    HRESULT r = IDirectDraw2_CreateSurface(DD(d), &desc, &s, NULL);
    *out = (PlatSurface)s;
    return r;
}

uint32_t plat_surface_release(PlatSurface s) { return IDirectDrawSurface_Release(SURF(s)); }

PlatDdResult plat_surface_lock(PlatSurface s, PlatLock *l)
{
    DDSURFACEDESC desc;
    zero(&desc, sizeof desc);
    desc.dwSize = sizeof desc;
    HRESULT r = IDirectDrawSurface_Lock(SURF(s), NULL, &desc, DDLOCK_WAIT, NULL);
    l->bits = desc.lpSurface;
    l->pitch = desc.lPitch;
    l->w = desc.dwWidth;
    l->h = desc.dwHeight;
    l->depth = desc.ddpfPixelFormat.dwRGBBitCount;
    l->rmask = desc.ddpfPixelFormat.dwRBitMask;
    l->gmask = desc.ddpfPixelFormat.dwGBitMask;
    l->bmask = desc.ddpfPixelFormat.dwBBitMask;
    return r;
}

PlatDdResult plat_surface_unlock(PlatSurface s) { return IDirectDrawSurface_Unlock(SURF(s), NULL); }

PlatDdResult plat_surface_fill(PlatSurface s, const PlatRect *r, uint32_t color)
{
    DDBLTFX fx;
    zero(&fx, sizeof fx);
    fx.dwSize = sizeof fx;
    fx.dwFillColor = color;
    return IDirectDrawSurface_Blt(SURF(s), (RECT *)r, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
}

PlatDdResult plat_surface_copy(PlatSurface dst, uint32_t x, uint32_t y, PlatSurface src, const PlatRect *r,
                               int wait)
{
    return IDirectDrawSurface_BltFast(SURF(dst), x, y, SURF(src), (RECT *)r, wait ? DDBLTFAST_WAIT : 0);
}

PlatDdResult plat_surface_flip(PlatSurface front, int wait)
{
    return IDirectDrawSurface_Flip(SURF(front), NULL, wait ? DDFLIP_WAIT : 0);
}

PlatDdResult plat_surface_can_flip(PlatSurface s) { return IDirectDrawSurface_GetFlipStatus(SURF(s), DDGFS_CANFLIP); }
PlatDdResult plat_surface_copied(PlatSurface s) { return IDirectDrawSurface_GetBltStatus(SURF(s), DDGBS_ISBLTDONE); }
PlatDdResult plat_surface_lost(PlatSurface s) { return IDirectDrawSurface_IsLost(SURF(s)); }
PlatDdResult plat_surface_restore(PlatSurface s) { return IDirectDrawSurface_Restore(SURF(s)); }

PlatDdResult plat_surface_set_palette(PlatSurface s, PlatPalette p)
{
    return IDirectDrawSurface_SetPalette(SURF(s), PAL(p));
}

/* ---- palettes ---- */

PlatDdResult plat_palette_create(PlatDisplay d, int all256, const PlatColor *colors, PlatPalette *out)
{
    IDirectDrawPalette *p = NULL;
    HRESULT r = IDirectDraw2_CreatePalette(DD(d), DDPCAPS_8BIT | (all256 ? DDPCAPS_ALLOW256 : 0),
                                           (PALETTEENTRY *)colors, &p, NULL);
    *out = (PlatPalette)p;
    return r;
}

PlatDdResult plat_palette_set(PlatPalette p, uint32_t first, uint32_t n, const PlatColor *colors)
{
    return IDirectDrawPalette_SetEntries(PAL(p), 0, first, n, (PALETTEENTRY *)colors);
}

void plat_palette_release(PlatPalette p) { IDirectDrawPalette_Release(PAL(p)); }

/* ---- the desktop's screen ---- */

int32_t plat_screen_width(void) { return GetSystemMetrics(SM_CXSCREEN); }
int plat_game_size(uint32_t *w, uint32_t *h) { (void)w, (void)h; return 0; } /* (DirectDraw: the original's modes) */
void plat_set_layout(uint32_t art_w, uint32_t art_h) { (void)art_w, (void)art_h; }
int plat_layout(uint32_t *art_w, uint32_t *art_h) { (void)art_w, (void)art_h; return 0; }
void plat_set_art_only(int on) { (void)on; }
int32_t plat_screen_height(void) { return GetSystemMetrics(SM_CYSCREEN); }

int32_t plat_screen_caps(int what)
{
    HDC dc = GetDC(NULL);
    int32_t v = GetDeviceCaps(dc, what);
    ReleaseDC(NULL, dc);
    return v;
}

void plat_system_palette(uint32_t first, uint32_t n, PlatColor *out)
{
    HDC dc = GetDC(NULL);
    GetSystemPaletteEntries(dc, first, n, (PALETTEENTRY *)out);
    ReleaseDC(NULL, dc);
}

void plat_system_palette_static(int keep)
{
    HDC dc = GetDC(NULL);
    SetSystemPaletteUse(dc, keep ? SYSPAL_STATIC : SYSPAL_NOSTATIC);
    ReleaseDC(NULL, dc);
}

void plat_default_palette(uint32_t first, uint32_t n, PlatColor *out)
{
    GetPaletteEntries(GetStockObject(DEFAULT_PALETTE), first, n, (PALETTEENTRY *)out);
}

/* ---- the window ---- */

/* the window class has its own DC (CS_OWNDC), which keeps the origin */
void plat_window_set_origin(PlatWindow w, int32_t x, int32_t y)
{
    HDC dc = GetDC((HWND)w);
    SetViewportOrgEx(dc, x, y, NULL);
    ReleaseDC((HWND)w, dc);
}

void plat_window_get_origin(PlatWindow w, PlatPoint *p)
{
    HDC dc = GetDC((HWND)w);
    GetViewportOrgEx(dc, (POINT *)p);
    ReleaseDC((HWND)w, dc);
}

void plat_window_to_logical(PlatWindow w, PlatPoint *p)
{
    HDC dc = GetDC((HWND)w);
    DPtoLP(dc, (POINT *)p, 1);
    ReleaseDC((HWND)w, dc);
}

void plat_window_invalidate(PlatWindow w) { InvalidateRect((HWND)w, NULL, TRUE); }
void plat_window_validate(PlatWindow w) { ValidateRect((HWND)w, NULL); }
void plat_window_update(PlatWindow w) { UpdateWindow((HWND)w); }

void plat_window_painted(PlatWindow w)
{
    PAINTSTRUCT ps;
    BeginPaint((HWND)w, &ps);
    EndPaint((HWND)w, &ps);
}

void plat_window_redraw_frame(PlatWindow w)
{
    DrawMenuBar((HWND)w);
    RedrawWindow((HWND)w, NULL, NULL, RDW_FRAME);
}

/* ---- the window's GDI palette ---- */

PlatWinPalette plat_win_palette_create(const void *log) { return (PlatWinPalette)CreatePalette(log); }
void plat_win_palette_delete(PlatWinPalette p) { DeleteObject((HPALETTE)p); }

void plat_win_palette_animate(PlatWinPalette p, uint32_t first, uint32_t n, const PlatColor *colors)
{
    AnimatePalette((HPALETTE)p, first, n, (const PALETTEENTRY *)colors);
}

uint32_t plat_window_realize(PlatWindow w, PlatWinPalette p, int background)
{
    HDC dc = GetDC((HWND)w);
    uint32_t r = (uint32_t)-1;
    if (SelectPalette(dc, p ? (HPALETTE)p : (HPALETTE)GetStockObject(DEFAULT_PALETTE), background))
        r = RealizePalette(dc);
    ReleaseDC((HWND)w, dc);
    return r;
}

void plat_window_fill(PlatWindow w, const PlatRect *r, uint32_t color)
{
    HDC dc = GetDC((HWND)w);
    if (!color) {
        FillRect(dc, (const RECT *)r, GetStockObject(BLACK_BRUSH));
    } else {
        HBRUSH b = CreateSolidBrush(color);
        if (b) {
            FillRect(dc, (const RECT *)r, b);
            DeleteObject(b);
        }
    }
    ReleaseDC((HWND)w, dc);
}

void plat_window_scroll(PlatWindow w, int32_t dx, int32_t dy, const PlatRect *r)
{
    HDC dc = GetDC((HWND)w);
    ScrollDC(dc, dx, dy, (const RECT *)r, (const RECT *)r, NULL, NULL);
    ReleaseDC((HWND)w, dc);
}

/* (ours) the overlay is the SDL layer's only (the map editor's panel) */
void plat_overlay_set(PlatOverlayFn fn) { (void)fn; }
void plat_overlay_text(int x, int y, uint32_t rgb, const char *text) { (void)x, (void)y, (void)rgb, (void)text; }
void plat_overlay_dirty(void) {}

/* (ours) the HD renderer is the SDL layer's only */
int plat_hd_on(void) { return 0; }
uint8_t *plat_hd_register(const void *bits, int32_t pitch, uint32_t w, uint32_t h)
{
    (void)bits, (void)pitch, (void)w, (void)h;
    return NULL;
}
void plat_hd_unregister(const void *bits) { (void)bits; }
uint8_t *plat_hd_twin(const void *bits)
{
    (void)bits;
    return NULL;
}
void plat_hd_written(const void *p, int32_t pitch, uint32_t w, uint32_t h) { (void)p, (void)pitch, (void)w, (void)h; }
void plat_hd_sync(const void *p, int32_t pitch, uint32_t w, uint32_t h) { (void)p, (void)pitch, (void)w, (void)h; }
void plat_hd_flush(void) {}
int plat_hd_has_twin(const void *bits) { (void)bits; return 0; }
uint32_t plat_hd_scale(void) { return 2; }
void plat_hd_halve(uint32_t *px, uint32_t w, uint32_t h) { (void)px, (void)w, (void)h; }
int plat_hd_packs_on(void) { return 0; }
void plat_hd_sprite(const void *bits, const PlatHdSprite *s, int phase) { (void)bits, (void)s, (void)phase; }
void plat_hd_export(uint64_t key, uint32_t w, uint32_t h, const uint16_t *src) { (void)key, (void)w, (void)h, (void)src; }
const uint32_t *plat_hd_pack(uint64_t key, uint32_t w, uint32_t h) { (void)key, (void)w, (void)h; return NULL; }
const uint8_t *plat_hd_shade(uint32_t w, uint32_t h, const uint16_t *src) { (void)w, (void)h, (void)src; return NULL; }
void plat_hd_free(const void *p) { (void)p; }
const uint32_t *plat_hd_team(const PlatHdSprite *s) { return s->rgba; }
const uint32_t *plat_hd_palette(uint32_t *gen) { *gen = 0; return NULL; }
const uint8_t *plat_hd_light(uint32_t w, uint32_t h, const uint16_t *src, const uint32_t *gains) { (void)w, (void)h, (void)src, (void)gains; return NULL; }
void plat_hd_fade(const PlatColor *full, uint32_t step, uint32_t steps) { (void)full, (void)step, (void)steps; }
void plat_hd_tile(const void *bits, const PlatHdTile *s) { (void)bits, (void)s; }
