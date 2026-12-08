/* The game logic, 0x100a621e-0x100a655f, 0x100a67c0 and 0x100a9fc8: energy wells appearing,
 * finding a well by its position, a well's fill sprite, IsoGetPlayerId (see mining.c for a well's fields; +0x15 is its appearing frame, +0x17 the time of
 * the next one, +0x1b the time between them). */
#include "iso_core.h"
#include "mining.h"
#include "radarmap.h"
#include "wells.h"

#define MSG ((uint32_t *)ORIG_PTR(0x101572c0))

static int32_t ftol(long double v) { return (int32_t)(int64_t)v; }

/* 0x100a621e: wells that are appearing (state 1) step through frames 1-5 when their time has
 * come; after frame 5 they show their fill frames, become active (state 2, frame 9), are
 * plotted on the radar (not in the map editor) and lose their extra sprite */
void __cdecl wells_appear_tick(void)
{
    for (int32_t k = 0; k < 0x28; k++) {
        uint8_t *w = g_iso + k * 0x2b + 0x1097;
        if (P(uint8_t, w, 0x14) != 1 || P(uint32_t, w, 0x17) >= I(uint32_t, 0x17dd))
            continue;
        if (P(uint8_t, w, 0x15) == 5) {
            uint32_t f = well_fill_frame(w, 0, 1);
            SpriteEmptyQueue(IP(void *, 0x181e), PP(void *, w, 0));
            uint32_t first = f * 7 - 1;
            SpriteSendMessage(IP(void *, 0x181e), PP(void *, w, 0), 1, (uint32_t *)ORIG_PTR(0x10157334));
            MSG[1] = first;
            MSG[2] = first + 6;
            MSG[3] = 0x60;
            SpritePostMessage(IP(void *, 0x181e), PP(void *, w, 0), 4, MSG);
            SpritePostMessage(IP(void *, 0x181e), PP(void *, w, 0), 4, (uint32_t *)ORIG_PTR(0x10157338));
            P(uint8_t, w, 0x14) = 2;
            P(uint8_t, w, 0x15) = 9;
            if (I(int32_t, ISO_HAVE_SPRITES))
                radar_plot_object(w, 0, 1);
            if (PP(void *, w, 0x1f)) {
                SpriteEmptyQueue(IP(void *, 0x181e), PP(void *, w, 0x1f));
                SpriteHide(IP(void *, 0x181e), PP(void *, w, 0x1f), 1);
                RtDelete(IP(void *, ISO_APP), P(uint32_t, w, 0x23));
                P(uint32_t, w, 0x23) = 0;
                PP_SET(void *, w, 0x1f, 0);
            }
        } else {
            P(uint32_t, w, 0x17) = I(uint32_t, 0x17dd) + P(uint32_t, w, 0x1b);
            P(uint8_t, w, 0x15)++;
            SpriteShow(IP(void *, 0x181e), PP(void *, w, 0), P(uint8_t, w, 0x15), 1);
        }
    }
}

/* IsoFindActiveEnergyWell: the well at (x, y), with its state in *state; in the map editor
 * (iso+0x17f5 == 1) any well, else only placed ones (state not 0). -1 if none */
int32_t __cdecl IsoFindActiveEnergyWellC(uint8_t *iso, int32_t x, int32_t y, uint32_t *state)
{
    g_iso_SET(iso);
    DebugStr((const char *)ORIG_PTR(0x10154268), x, y, state);
    for (int32_t k = 0; k < 0x28; k++) {
        uint8_t *w = g_iso + k * 0x2b + 0x1097;
        DebugStr((const char *)ORIG_PTR(0x1015428c), (uint32_t)P(uint8_t, w, 0x14), P(int32_t, w, 4), P(int32_t, w, 8));
        if ((I(int32_t, 0x17f5) == 1 || P(uint8_t, w, 0x14)) && P(int32_t, w, 4) == x && P(int32_t, w, 8) == y) {
            *state = P(uint8_t, w, 0x14);
            return k;
        }
    }
    return -1;
}

/* 0x100a67c0: a mining structure's well sprite shows how full its well is: with no well
 * (u+0xfa < 0) the first frame, else frame n - trunc(n * left / total) of its n - 1
 * frames, moved to the structure's position and level when it changes */
void __cdecl well_info_update(uint8_t *u, uint8_t *w)
{
    uint8_t *s = PP(uint8_t *, u, 0x102);
    if (!s)
        return;
    if (P(int32_t, u, 0xfa) < 0) {
        SpriteShow(IP(void *, 0x181e), s, 0, 1);
        return;
    }
    uint32_t n = P(int32_t, s, 0x8c) - 1;
    double q = (double)((long double)P(int32_t, w, 0xc) / (long double)P(int32_t, w, 0x10));
    int32_t f = (int32_t)n - ftol((long double)n * q);
    if (P(int32_t, s, 0x74) == f)
        return;
    uint32_t *msg = (uint32_t *)ORIG_PTR(0x10157278);
    msg[1] = P(int16_t, u, 0x52);
    msg[2] = P(int16_t, u, 0x54);
    SpriteSendMessage(IP(void *, 0x181e), s, 4, msg);
    SpriteSetLevel(IP(void *, 0x181e), s, P(int16_t, u, 0x66) + 1);
    SpriteShow(IP(void *, 0x181e), s, f, 1);
}

/* IsoGetPlayerId: the local player */
uint32_t __stdcall IsoGetPlayerIdC(uint8_t *iso)
{
    g_iso_SET(iso);
    return I(uint32_t, ISO_LOCAL_PLAYER);
}
