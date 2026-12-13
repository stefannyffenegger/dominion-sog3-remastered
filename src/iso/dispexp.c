/* The game logic, 0x100ae68b-0x100aed6a: scrolling, scenario and display exports. */
#include "iso_core.h"
#include "imports.h"
#include "debugtime.h"
#include "dispexp.h"
#include "platform.h"

static int32_t g_art_w, g_art_h;

int iso_art_size(int32_t *w, int32_t *h)
{
    if (!g_art_w)
        return 0;
    *w = g_art_w, *h = g_art_h;
    return 1;
}

/* ours, free sizes: how much lower than the screen's middle the coordinates' origin lies
 * (the art's screen sits at the bottom of the larger one; spritelib.c free_origin_shift):
 * the original places some sprites from the screen's size as if the origin were in the
 * middle. 0 in the original's modes */
int32_t iso_free_shift(void)
{
    uint32_t gw, gh;
    int32_t h = I(int32_t, 0xd722);
    if (!g_art_w || !plat_game_size(&gw, &gh) || I(int32_t, 0xd70e) != (int32_t)gw || h != (int32_t)gh ||
        g_art_h > h)
        return 0;
    return (g_art_h - 1) / 2 + (h - g_art_h) - (h - 1) / 2;
}

/* free sizes: the battle at the game's size, with the art of the mode the script chose */
static void free_size(int32_t *w, int32_t *h)
{
    uint32_t gw, gh;
    if (!plat_game_size(&gw, &gh))
        return;
    if (g_art_w && *w == (int32_t)gw && *h == (int32_t)gh)
        return; /* (the game's size again: the same art) */
    g_art_w = g_art_h = 0;
    plat_set_layout(0, 0);
    if ((*w == 640 && *h == 480) || (*w == 800 && *h == 600) || (*w == 1024 && *h == 768) || (*w == 1280 && *h == 1024)) {
        g_art_w = *w, g_art_h = *h;
        *w = (int32_t)gw, *h = (int32_t)gh;
        plat_set_layout((uint32_t)g_art_w, (uint32_t)g_art_h);
    }
}

/* IsoSetScrollRate: the scroll steps (iso+0xd712, 0xd726) and the scroll delay (iso+0x130,
 * the previous one returned) */
uint32_t __stdcall IsoSetScrollRateC(uint8_t *iso, uint32_t dx, uint32_t dy, uint32_t delay)
{
    g_iso_SET(iso);
    uint32_t was = I(uint32_t, 0x130);
    I(uint32_t, 0xd712) = dx;
    I(uint32_t, 0xd726) = dy;
    I(uint32_t, 0x130) = delay;
    return was;
}

/* IsoGetScenarioInfo: the map's size in cells and pixels (and half that), its variant, and
 * the numbers of units and objects */
int32_t __stdcall IsoGetScenarioInfoC(uint8_t *iso, uint32_t *out)
{
    g_iso_SET(iso);
    out[0] = I(uint32_t, ISO_MAP_W);
    out[1] = I(uint32_t, ISO_MAP_H);
    out[2] = (uint32_t)(I(int32_t, 0xcd7e) * I(int32_t, ISO_MAP_W));
    out[3] = (I(uint32_t, 0xc34e) >> 1) * I(uint32_t, ISO_MAP_H);
    out[4] = (uint32_t)(I(int32_t, 0xcd7e) * I(int32_t, ISO_MAP_W)) >> 1;
    out[5] = (I(uint32_t, 0xc34e) >> 1) * I(uint32_t, ISO_MAP_H) >> 1;
    out[6] = I(uint16_t, 0xc340);
    out[7] = I(uint32_t, ISO_UNIT_COUNT);
    out[8] = I(uint32_t, 0x1b4d);
    return 1;
}

/* IsoGetDisplayMode */
void __stdcall IsoGetDisplayModeC(uint8_t *iso, uint32_t *w, uint32_t *h, uint32_t *bpp, uint32_t *refresh)
{
    g_iso_SET(iso);
    uint32_t r;
    RtGetDisplayMode(IP(void *, ISO_APP), w, h, bpp, &r);
    *refresh = r;
}

static void view_size(int32_t w, int32_t h, int32_t ox, int32_t oy)
{
    I(int32_t, 0xd716) = w - (ox < 0 ? -ox : ox);
    I(int32_t, 0xd72a) = h - (oy < 0 ? -oy : oy);
    I(int32_t, 0xd71a) = ox;
    I(int32_t, 0xd72e) = oy;
}

/* IsoSetScreenRes: the view's size (the screen less its offsets) and, with `set`, the
 * display mode. The original then only builds a debug description of the buffers */
int32_t __stdcall IsoSetScreenResC(uint8_t *iso, int32_t w, int32_t h, uint32_t bpp, int32_t ox, int32_t oy,
                                   int32_t set, uint32_t v128)
{
    g_iso_SET(iso);
    /* (ours) free sizes for a battle view, which leaves room for the interface (offsets);
     * a screen without offsets (the statistics at a match's end, 640x480) is shown as the
     * menus are, scaled to the window */
    uint32_t gw, gh;
    if (ox || oy) {
        free_size(&w, &h);
    } else if (plat_game_size(&gw, &gh)) {
        g_art_w = g_art_h = 0;
        plat_set_layout(0, 0);
    }
    view_size(w, h, ox, oy);
    I(uint32_t, 0x128) = v128;
    I(int32_t, 0xd70e) = w;
    I(int32_t, 0xd722) = h;
    iso_debug_print();
    if (I(int32_t, 0x175) && I(uint32_t, 0x1816)) /* (ours: a network player is ready for the match) */
        ((void(__cdecl *)(uint32_t))imp_DPLoadReady)(I(uint32_t, 0x1816));
    if (!set)
        return 1;
    if (!RtSetDisplayMode(IP(void *, ISO_APP), (uint32_t)w, (uint32_t)h, bpp, I(uint32_t, 0xd79f), 0, 0, I(int32_t, 0xd79f)))
        return 0;
    RtGetDirectDrawStats(IP(void *, ISO_APP), g_iso + 0x1087, g_iso + 0x108b, g_iso + 0x108f);
    return 1;
}

/* IsoSetDisplayMode: as IsoSetScreenRes, with the display flags (iso+0xd79f); the mode is
 * set when asked or with flags */
int32_t __stdcall IsoSetDisplayModeC(uint8_t *iso, int32_t w, int32_t h, uint32_t bpp, int32_t ox, int32_t oy,
                                     int32_t set, int32_t flags, uint32_t unused)
{
    (void)unused;
    g_iso_SET(iso);
    view_size(w, h, ox, oy);
    int32_t change = set || flags;
    if (!flags)
        flags = 1; /* a windowed mode (Dominion.ini DirectDraw=0) is full screen: the windowed mode
                    * was dropped in step 3b */
    I(int32_t, 0xd79f) = flags;
    I(uint32_t, 0x128) = I(uint32_t, 0xd79f);
    I(int32_t, 0xd70e) = w;
    I(int32_t, 0xd722) = h;
    iso_debug_print();
    if (!change)
        return 1;
    return RtSetDisplayMode(IP(void *, ISO_APP), (uint32_t)w, (uint32_t)h, bpp, (uint32_t)flags, 0, 0, I(int32_t, 0xd79f));
}

/* IsoGetScreenPos: the view's position on the map */
void __stdcall IsoGetScreenPosC(uint8_t *iso, int32_t *x, int32_t *y)
{
    g_iso_SET(iso);
    *x = I(int32_t, 0xcd82);
    *y = I(int32_t, 0xcd86);
}
