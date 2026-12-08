/* The game logic: small exported getters and setters (0x1009ddf8, 0x1009ff15, 0x100a1838,
 * 0x100a51cf, 0x100a51f6, 0x100a56e4, 0x100a9caa, 0x100ae4eb-0x100ae728). Not reached by a test. */
#include "iso_core.h"
#include "unitinfo.h"
#include "status.h"
#include "groupmove.h"
#include "playerinfo.h"
#include "unitdelete.h"
#include "movement.h"
#include "msgbox.h"
#include "exports.h"
#include "smallexp.h"
#include "crt.h"
#include "strfmt.h"

#define orig_strlen crt_strlen

/* 0x1009ddf8: the name of unit type `type` written into string resource `res`; its length
 * (0 without the string) */
uint32_t __cdecl IsoGetUnitTypeStringC(uint8_t *iso, int32_t type, uint32_t res)
{
    g_iso_SET(iso);
    char *s = (char *)RtGetString(IP(void *, ISO_APP), res);
    if (!s)
        return 0;
    unit_type_name(type, s);
    return orig_strlen(s);
}

/* 0x1009ff15: does nothing but take the state when the unit exists (the check made with the
 * previous state); always 0 */
int32_t __stdcall IsoRepairUnitC(uint8_t *iso, int32_t id, int32_t unused)
{
    (void)unused;
    if (id && IPA(uint8_t *, ISO_UNITS, id))
        g_iso_SET(iso);
    return 0;
}

/* 0x100a51cf: the build bar's tab set (+0xc33f) */
uint8_t __cdecl IsoGetTabsetC(uint8_t *iso)
{
    g_iso_SET(iso);
    return I(uint8_t, 0xc33f);
}

/* 0x100a51f6: the cel of build button `slot` of tab `tab` (+0x2f2, 0x31 per slot, 0xc4 per
 * tab) */
uint8_t __stdcall IsoGetTabsetBuildCelC(uint8_t *iso, int32_t tab, int32_t slot)
{
    g_iso_SET(iso);
    return I(uint8_t, slot * 0x31 + tab * 0xc4 + 0x2f2);
}

/* 0x100a56e4: whether `side` may build `type` (+0x182, 0x29 per side, one byte per kind) */
uint8_t __stdcall IsoGetBuildInfoC(uint8_t *iso, uint32_t type, int32_t side)
{
    g_iso_SET(iso);
    return I(uint8_t, (type >> 2) + side * 0x29 + 0x182);
}

/* 0x100ae604: the fog of war switched (+0x17a3); the old setting */
uint32_t __stdcall IsoFogOfWarC(uint8_t *iso, uint32_t on)
{
    g_iso_SET(iso);
    uint32_t old = I(uint32_t, 0x17a3);
    I(uint32_t, 0x17a3) = on;
    return old;
}

/* 0x100ae641, 0x100ae666: the game clock (+0x17dd), the version (+0x184e) */
uint32_t __stdcall IsoGetGameClockC(uint8_t *iso)
{
    g_iso_SET(iso);
    return I(uint32_t, 0x17dd);
}
uint32_t __stdcall IsoGetVersionC(uint8_t *iso)
{
    g_iso_SET(iso);
    return I(uint32_t, 0x184e);
}

/* 0x100ae6e6: the scroll steps (+0xd712, +0xd726); the scroll rate (+0x130) */
uint32_t __stdcall IsoGetScrollRateC(uint8_t *iso, uint32_t *x, uint32_t *y)
{
    g_iso_SET(iso);
    *x = I(uint32_t, 0xd712);
    *y = I(uint32_t, 0xd726);
    return I(uint32_t, 0x130);
}

/* 0x100a1838: unit `id`'s record, 0 without one */
void *__cdecl IsoAPIGetUnitC(uint8_t *iso, uint16_t id)
{
    g_iso_SET(iso);
    return id ? IPA(uint8_t *, ISO_UNITS, id) : 0;
}

/* 0x100a9caa: the first of the 0x800 objects (+0x192c, 0x12 bytes each) whose sprite's box
 * holds the point (x, y): its index (its +10 in `*info`); -1 (and 0) for none */
int32_t __stdcall IsoFindObjectC(uint8_t *iso, LONG x, LONG y, uint32_t *info)
{
    g_iso_SET(iso);
    for (int32_t i = 0; i < 0x800; i++) {
        int32_t res = P(int32_t, IP(uint8_t *, 0x192c), i * 0x12);
        if (res <= 0)
            continue;
        RECT r;
        void *o = RtGetResource(IP(void *, ISO_APP), (uint32_t)res);
        SpriteGetBounds(IP(void *, ISO_HSL), PTR32_AT(void *, o, 1), &r);
        POINT pt = {x, y};
        if (rc_contains(&r, pt.x, pt.y)) {
            *info = P(uint16_t, IP(uint8_t *, 0x192c), i * 0x12 + 10);
            DebugStr((const char *)ORIG_PTR(0x101577d8), i);
            return i;
        }
    }
    *info = 0;
    return -1;
}

/* 0x100ae4eb: every object's sprite shown (at its current cel) or, with `show` 0, told
 * 0x10157324: 1 */
int32_t __stdcall IsoShowUnitsC(uint8_t *iso, int32_t show)
{
    g_iso_SET(iso);
    for (int32_t i = 0; i < I(int32_t, 0x1b43); i++) {
        uint32_t id = IP(uint32_t *, 0xd67a)[i];
        uint8_t *u = (uint16_t)id ? IPA(uint8_t *, ISO_UNITS, id & 0xffff) : NULL;
        if (!u)
            continue;
        void *spr = PP(void *, u, 4);
        if (!show)
            SpriteSendMessage(IP(void *, ISO_HSL), spr, 1, (const uint32_t *)ORIG_PTR(0x10157324));
        else
            SpriteShow(IP(void *, ISO_HSL), spr, P(uint32_t, spr, 0x74), 1);
    }
    return 1;
}

/* 0x100a5939: the interface effects table taken from resource `res` (+0x18fc, +0xcdae);
 * whether it loaded */
int32_t __stdcall IsoInitIntfFXTableC(uint8_t *iso, uint32_t res)
{
    g_iso_SET(iso);
    int ok = RtLoad(IP(void *, ISO_APP), res) != 0;
    if (ok) {
        I(uint32_t, 0x18fc) = *(uint32_t *)RtGetResource(IP(void *, ISO_APP), res);
        I(uint32_t, 0xcdae) = res;
    }
    return ok;
}

/* 0x100a5c7a: build button `slot` of tab `tab` gets its two light values (+0x2ea, +0x2ee) */
void __cdecl IsoInsureBuildLightsC(uint8_t *iso, int32_t tab, int32_t slot, uint32_t a, uint32_t b)
{
    g_iso_SET(iso);
    I(uint32_t, slot * 0x31 + tab * 0xc4 + 0x2ea) = a;
    I(uint32_t, slot * 0x31 + tab * 0xc4 + 0x2ee) = b;
}

/* 0x100a0d79: map view bookmark `k` (0-7, +0xe034, 0xc bytes each): with `store` the view's
 * place kept, else the view scrolled back to a kept one; 0 for a bad or empty bookmark */
int32_t __stdcall IsoSetRecallMapViewC(uint8_t *iso, uint32_t k, int32_t store)
{
    g_iso_SET(iso);
    if (k >= 8 || (!store && !I(int32_t, 0xe03c + k * 0xc)))
        return 0;
    if (!store) {
        view_scroll_to(I(int32_t, 0xe034 + k * 0xc), I(int32_t, 0xe038 + k * 0xc));
    } else {
        int32_t p[2];
        SpriteGetScrollPos(IP(void *, ISO_HSL), p);
        I(int32_t, 0xe034 + k * 0xc) = -p[0];
        I(int32_t, 0xe038 + k * 0xc) = -p[1];
        I(int32_t, 0xe03c + k * 0xc) = 1;
    }
    return 1;
}

#define CPOINT(p, k, off) I(int32_t, (p) * ISO_PLAYER_SIZE + (k) * 0xc + (off))

/* 0x100a0b9d: the view scrolls to `player`'s command point `k` (0 rendezvous, 1
 * withdrawal: +0x2dab/+0x2daf, set +0x2db3); +0x17bb and +0x144 cleared. 0 for none */
int32_t __stdcall IsoGotoCommandPointC(uint8_t *iso, uint32_t player, uint32_t k)
{
    g_iso_SET(iso);
    if (player >= 8 || k >= 2 || !CPOINT(player, k, 0x2db3))
        return 0;
    view_scroll_to(CPOINT(player, k, 0x2dab), CPOINT(player, k, 0x2daf));
    I(int16_t, 0x17bb) = 0;
    I(int32_t, 0x144) = 0;
    return 1;
}

/* 0x100a0c88: `player`'s selection is sent to its command point `k` (`group_move`). 0 for
 * no point or no selection */
int32_t __stdcall IsoSendToCommandPointC(uint8_t *iso, uint32_t player, uint32_t k)
{
    g_iso_SET(iso);
    if (player >= 8 || k >= 2 || !CPOINT(player, k, 0x2db3) || I(int32_t, 0x1b23 + player * 4) < 1)
        return 0;
    group_move((int32_t)player, CPOINT(player, k, 0x2dab), (uint32_t)CPOINT(player, k, 0x2daf), 2, 10, 1, 1);
    return 1;
}

/* the command point marker's animation: frames from bytes +0xbf24 + `k` * 4 (and the next),
 * speed 100, through the original's shared message 0x101572c0 */
static void cpoint_anim(void *spr, uint32_t first, uint32_t last, int send)
{
    G(uint32_t, 0x101572c4) = first;
    G(uint32_t, 0x101572c8) = last;
    G(uint32_t, 0x101572cc) = 100;
    if (send)
        SpriteSendMessage(IP(void *, ISO_HSL), spr, 4, (const uint32_t *)ORIG_PTR(0x101572c0));
    else
        SpritePostMessage(IP(void *, ISO_HSL), spr, 4, (const uint32_t *)ORIG_PTR(0x101572c0));
}

/* 0x100a061d: `player`'s command point `k` set at the screen point (x, y) (plus the scroll
 * +0xcd82/+0xcd86). For the local player its marker (+0x1806 + k * 4) is placed a level
 * 10000 below it and animated: in (frames +0xbf24/+0xbf25, or +0xbf28/+0xbf29 for a
 * withdrawal point), then 0x10157334, then looping (+0xbf26/+0xbf27 or +0xbf2a/+0xbf2b) and
 * 0x10157338 */
void __stdcall IsoSetCommandPointC(uint8_t *iso, uint32_t player, uint32_t k, int32_t x, int32_t y)
{
    g_iso_SET(iso);
    if (player >= 8 || k >= 2)
        return;
    int32_t wx = x + I(int32_t, 0xcd82), wy = y + I(int32_t, 0xcd86);
    DebugStr((const char *)ORIG_PTR(0x10153b38), player, k);
    DebugStr((const char *)ORIG_PTR(0x10153b58));
    DebugStr((const char *)ORIG_PTR(0x10153b64), wx);
    DebugStr((const char *)ORIG_PTR(0x10153b74), wy);
    CPOINT(player, k, 0x2db3) = 1;
    CPOINT(player, k, 0x2dab) = wx;
    CPOINT(player, k, 0x2daf) = wy;
    void *spr;
    if (I(uint32_t, 0x1b65) != player || !(spr = IP(void *, 0x1806 + k * 4)))
        return;
    SpriteSetProcessMsgs(IP(void *, ISO_HSL), spr, 1);
    SpriteSetLevel(IP(void *, ISO_HSL), spr, wy + 10000);
    SpriteSetPosition(IP(void *, ISO_HSL), spr, wx, wy, 0);
    uint32_t b = 0xbf24 + k * 4;
    cpoint_anim(spr, I(uint8_t, b), I(uint8_t, b + 1), 1);
    SpritePostMessage(IP(void *, ISO_HSL), spr, 1, (const uint32_t *)ORIG_PTR(0x10157334));
    cpoint_anim(spr, I(uint8_t, b + 2), I(uint8_t, b + 3), 0);
    SpritePostMessage(IP(void *, ISO_HSL), spr, 4, (const uint32_t *)ORIG_PTR(0x10157338));
}

/* 0x100a0996: `player`'s command point `k` removed; the local player's marker plays its
 * in-animation backwards (only when the point was set) and is told 0x10157324. 0 for a
 * bad point */
int32_t __stdcall IsoDeleteCommandPointC(uint8_t *iso, uint32_t player, uint32_t k)
{
    g_iso_SET(iso);
    DebugStr((const char *)ORIG_PTR(0x10153b84), player, k);
    if (player >= 8 || k >= 2)
        return 0;
    DebugStr((const char *)ORIG_PTR(0x10153ba4), player, k);
    DebugStr((const char *)ORIG_PTR(0x10153bc4));
    void *spr = IP(void *, 0x1806 + k * 4);
    if (I(uint32_t, 0x1b65) == player && spr) {
        uint32_t b = 0xbf24 + k * 4;
        G(uint32_t, 0x101572c8) = I(uint8_t, b);
        G(uint32_t, 0x101572c4) = I(uint8_t, b + 1);
        G(uint32_t, 0x101572cc) = 100;
        if (CPOINT(player, k, 0x2db3))
            SpriteSendMessage(IP(void *, ISO_HSL), spr, 4, (const uint32_t *)ORIG_PTR(0x101572c0));
        SpritePostMessage(IP(void *, ISO_HSL), spr, 1, (const uint32_t *)ORIG_PTR(0x10157324));
    }
    CPOINT(player, k, 0x2db3) = 0;
    CPOINT(player, k, 0x2dab) = 0;
    CPOINT(player, k, 0x2daf) = 0;
    return 1;
}

/* 0x100a0318: `player`'s main plant (+0xd6cb). Not reached by a test. */
uint16_t __cdecl main_plant_of(int32_t player) { return I(uint16_t, 0xd6cb + player * 2); }

/* 0x100a0e7c: `player`'s selection retreats. For the local player: to its withdrawal
 * point, else its rendezvous point, else 100 below its main plant. Otherwise (or with none
 * of these) each selected unit goes back keeping its offset from the first: the first to a
 * meeting point (`unit_send_to_meeting`), the others to the same sector. 0 without a
 * selection */
int32_t __stdcall IsoAutoRetreatC(uint8_t *iso, uint32_t player)
{
    g_iso_SET(iso);
    if (player > 7 || I(int32_t, 0x1b23 + player * 4) < 1)
        return 0;
    if (I(uint32_t, 0x1b65) == player) {
        if (I(int32_t, player * ISO_PLAYER_SIZE + 0x2dbf) == 1)
            return IsoSendToCommandPointC(iso, player, 1);
        if (I(int32_t, player * ISO_PLAYER_SIZE + 0x2db3) == 1)
            return IsoSendToCommandPointC(iso, player, 0);
        uint8_t *plant = IPA(uint8_t *, ISO_UNITS, main_plant_of((int32_t)player));
        if (plant) {
            group_move((int32_t)player, P(int16_t, plant, 0x52), (uint32_t)(P(int16_t, plant, 0x54) + 100), 2, 10, 1, 1);
            return 1;
        }
    }
    int32_t x0 = -1, y0 = 0, sector = -1;
    int32_t n = I(int32_t, 0x1b23 + player * 4);
    for (int32_t i = 0; i < n; i++) {
        uint16_t id = IP(uint16_t *, 0x193c + player * 4)[i];
        uint8_t *u = id ? IPA(uint8_t *, ISO_UNITS, id) : NULL;
        if (!u)
            continue;
        if (x0 == -1) {
            x0 = P(int16_t, u, 0x52);
            y0 = P(int16_t, u, 0x54);
        }
        int32_t dx = x0 - P(int16_t, u, 0x52), dy = y0 - P(int16_t, u, 0x54);
        if (sector < 0)
            sector = unit_send_to_meeting(id, dx, dy, i);
        else
            unit_send_to_kt(id, sector, dx, dy, i);
    }
    return 1;
}

/* 0x100a1b3d: energy well `w`'s oil +0xc, total +0x10 and interval +0x1b read (`set` 0) or
 * written, when the well is in use. Not reached by a test. */
void __cdecl IsoAPIGetEnergyWellInfoC(uint8_t *iso, int32_t set, uint32_t w, uint32_t *oil, uint32_t *total, uint32_t *interval)
{
    g_iso_SET(iso);
    uint8_t *e = iso + 0x1097 + (w & 0xffff) * 0x2b;
    if (!P(uint8_t, e, 0x14))
        return;
    if (!set) {
        *oil = P(uint32_t, e, 0xc);
        *total = P(uint32_t, e, 0x10);
        *interval = P(uint32_t, e, 0x1b);
    } else {
        P(uint32_t, e, 0xc) = *oil;
        P(uint32_t, e, 0x10) = *total;
        P(uint32_t, e, 0x1b) = *interval;
    }
}

/* 0x100a1fc1: bridge `id` (types 0x88-0x9f) deleted with all its pieces both ways (+0xf6,
 * +0xf8); 0 when a piece cannot be deleted, else the last delete's result. Not a bridge:
 * the original returns a pointer with its low byte cleared (the state, or the unit),
 * kept. Not reached by a test. */
uint32_t __cdecl IsoDeleteBridgeC(uint8_t *iso, uint16_t id)
{
    g_iso_SET(iso);
    uint8_t *u;
    if (!id)
        return (uint32_t)(uintptr_t)iso & 0xffffff00;
    u = IPA(uint8_t *, ISO_UNITS, id);
    if (P(int32_t, u, 0x10) <= 0x87 || P(int32_t, u, 0x10) >= 0xa0)
        return (uint32_t)(uintptr_t)u & 0xffffff00;
    uint16_t a = P(uint16_t, u, 0xf6), b = P(uint16_t, u, 0xf8);
    while (a) {
        uint16_t next = P(uint16_t, IPA(uint8_t *, ISO_UNITS, a), 0xf6);
        if (!IsoDeleteUnitC(g_iso, a, 0))
            return 0;
        a = next;
    }
    while (b) {
        uint16_t next = P(uint16_t, IPA(uint8_t *, ISO_UNITS, b), 0xf8);
        if (!IsoDeleteUnitC(g_iso, b, 0))
            return 0;
        b = next;
    }
    return (uint32_t)IsoDeleteUnitC(g_iso, id, 0);
}

/* 0x100a2bb9: whether a colony has room: always 1 (the count of the player's colonies after
 * it is jumped over). Not reached by a test. */
int32_t __stdcall IsoColonySpaceAvailC(uint8_t *iso, uint32_t player, uint32_t type)
{
    (void)player, (void)type;
    g_iso_SET(iso);
    return 1;
}

/* 0x100a5d0f: the two placement slots (+0x1832, +0x1836): with `scan` 0 slot `k` is taken
 * (returned, then -1); otherwise both are cleared and filled from the 20 interface entries
 * at +0x1b61 that are 0x1e (slot entry / 10 gets entry % 10): -1. Not reached by a test. */
int32_t __cdecl IsoIntfPlacementC(uint8_t *iso, int32_t k, int32_t scan)
{
    g_iso_SET(iso);
    if (!scan) {
        int32_t v = I(int32_t, 0x1832 + k * 4);
        I(int32_t, 0x1832 + k * 4) = -1;
        return v;
    }
    int32_t *e = IP(int32_t *, 0x1b61);
    I(int32_t, 0x1832) = -1;
    I(int32_t, 0x1836) = -1;
    for (int32_t i = 0; i < 0x14; i++, e++)
        if (*e == 0x1e)
            I(int32_t, 0x1832 + (i / 10) * 4) = i % 10;
    return -1;
}

/* 0x100a5ede: the build queue's two slots (+0x183a: index and value, twice): with `scan`
 * 0 they are copied out and cleared (-1); otherwise filled from resource `res`'s table (the
 * last entry above 0 among the first 10 of each of its two rows). Not reached by a test. */
void __cdecl IsoIntfScanBuildQueueC(uint8_t *iso, uint32_t res, int32_t scan, uint32_t *out)
{
    g_iso_SET(iso);
    if (!scan) {
        for (int i = 0; i < 4; i++)
            out[i] = I(uint32_t, 0x183a + i * 4);
        for (int i = 0; i < 0x10; i++)
            I(uint8_t, 0x183a + i) = 0xff;
        return;
    }
    if (!RtLoad(IP(void *, ISO_APP), res))
        return;
    int32_t *t = PTR32_AT(int32_t *, RtGetResource(IP(void *, ISO_APP), res), 0);
    for (int i = 0; i < 0x10; i++)
        I(uint8_t, 0x183a + i) = 0xff;
    for (uint32_t i = 0; i < 10; i++)
        for (uint32_t row = 0; row < 2; row++) {
            int32_t v = *(int32_t *)((uint8_t *)(uintptr_t)t[0] + i * 4 + (uint32_t)t[0xb] * row * 4);
            if (v > 0) {
                I(uint32_t, 0x183a + row * 8) = i;
                I(int32_t, 0x183e + row * 8) = v;
            }
        }
}

/* 0x100a655f: the developers' refinery box: for the first player with exactly one unit
 * selected, when it is a refinery, a message box with its data and its well's (the game
 * paused meanwhile): 1; else 0. Not reached by a test. */
int32_t __cdecl IsoDisplayRefineryInfoC(uint8_t *iso)
{
    g_iso_SET(iso);
    int32_t p = -1;
    for (int32_t k = 0; k < 8; k++)
        if (I(int32_t, 0x1b23 + k * 4) == 1) {
            p = k;
            break;
        }
    if (p == -1)
        return 0;
    uint16_t id = IP(uint16_t *, 0x193c + p * 4)[0];
    uint8_t *u = id ? IPA(uint8_t *, ISO_UNITS, id) : NULL;
    if (!u || P(int32_t, u, 0x10) != 0x5c)
        return 0;
    char title[128], text[2048];
    IsoPauseGame(iso, 1, 1);
    str_printf(title, (const char *)ORIG_PTR(0x101542a8), id, P(uint32_t, u, 0xc), P(uint8_t, u, 0x14), P(int16_t, u, 0x52), P(int16_t, u, 0x54), P(int16_t, u, 0x66));
    if (P(int32_t, u, 0xfa) < 0) {
        str_printf(text, (const char *)ORIG_PTR(0x101544bc), P(int32_t, u, 0xfa), P(int16_t, u, 0x42), P(uint8_t, u, 0x14));
    } else {
        uint8_t *w = g_iso + P(int32_t, u, 0xfa) * 0x2b;
        str_printf(text, (const char *)ORIG_PTR(0x101542f0), P(int32_t, u, 0xfa), P(int16_t, u, 0x42), P(uint32_t, w, 0x109b), P(uint32_t, w, 0x109f), P(uint8_t, w, 0x10ab), P(uint32_t, w, 0x10a3), P(uint32_t, w, 0x10a7), P(uint8_t, w, 0x10ac), P(uint8_t, w, 0x10ad), P(uint32_t, w, 0x10ae), P(uint32_t, w, 0x10b2), P(uint32_t, w, 0x10be));
    }
    message_box(0, text, title, 0);
    IsoPauseGame(iso, 0, 1);
    return 1;
}

/* 0x100a189e: the mission's info read (`set` 0) or written: four words (+0x1914, +0x1918,
 * +0x191c, +0x1928) and +0x18d8; when read, also pointers to the tables +0x1908 (3 words),
 * +0x1860 (30 names) and seven 0x20-byte text fields (+0xd9e6 on), and each player's byte
 * through +0x2dfd and its side (+0x1b9f) into the two 8-byte arrays; when written, the
 * tables' contents (the names from the second), those bytes, and each player's side set
 * with `IsoSetRace`. Not reached by a test. */
void __cdecl IsoAPIGetMissionInfoC(uint8_t *iso, int32_t set, uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d,
                                   int32_t *t1908, uint32_t *e, int32_t *t1860, int32_t *s1, int32_t *s2, int32_t *s3,
                                   int32_t *s4, int32_t *s5, int32_t *s6, int32_t *s7, uint8_t *bytes, uint8_t *sides)
{
    g_iso_SET(iso);
    if (!set) {
        *a = I(uint32_t, 0x1914);
        *b = I(uint32_t, 0x1918);
        *c = I(uint32_t, 0x191c);
        *d = I(uint32_t, 0x1928);
        *e = I(uint32_t, 0x18d8);
        *t1860 = (int32_t)(uintptr_t)(g_iso + 0x1860);
        *t1908 = (int32_t)(uintptr_t)(g_iso + 0x1908);
        *s1 = (int32_t)(uintptr_t)(g_iso + 0xd9e6);
        *s3 = (int32_t)(uintptr_t)(g_iso + 0xda06);
        *s5 = (int32_t)(uintptr_t)(g_iso + 0xda26);
        *s2 = (int32_t)(uintptr_t)(g_iso + 0xda46);
        *s4 = (int32_t)(uintptr_t)(g_iso + 0xda66);
        *s6 = (int32_t)(uintptr_t)(g_iso + 0xda86);
        *s7 = (int32_t)(uintptr_t)(g_iso + 0xdaa6);
        for (int p = 0; p < 8; p++) {
            bytes[p] = *IP(uint8_t *, p * ISO_PLAYER_SIZE + 0x2dfd);
            sides[p] = I(uint8_t, p * ISO_PLAYER_SIZE + 0x1b9f);
        }
        return;
    }
    I(uint32_t, 0x1914) = *a;
    I(uint32_t, 0x1918) = *b;
    I(uint32_t, 0x191c) = *c;
    I(uint32_t, 0x1928) = *d;
    I(uint32_t, 0x18d8) = *e;
    for (int i = 0; i < 3; i++)
        I(int32_t, 0x1908 + i * 4) = t1908[i];
    for (int i = 1; i < 0x1e; i++)
        I(int32_t, 0x1860 + i * 4) = t1860[i];
    for (int p = 0; p < 8; p++) {
        *IP(uint8_t *, p * ISO_PLAYER_SIZE + 0x2dfd) = bytes[p];
        IsoSetRace(g_iso, p, sides[p], 0);
    }
}

/* 0x100a1bf1: unit `id`'s info read (`set` 0) or written: type +0xc, place, group +0x15,
 * player +0x14, facing +0x79, level +0x30, +0x2b, flag +0x3e bit 11, the two bytes of its
 * +0x3a1 block, its pad +0x108 and side +0x16. Writing a bridge piece (+0x10 as a byte in
 * 0x88-0x9f) sets the shared fields on all its pieces (first along +0xf6, then from the
 * clicked one along +0xf8); writing another unit sets all, and a unit below type 0x40 gets
 * its frames for the facing. 0 without a unit. Not reached by a test. */
int32_t __cdecl IsoAPIGetUnitInfoC(uint8_t *iso, int32_t set, uint16_t id, uint32_t *type, uint16_t *x, uint16_t *y,
                                   uint8_t *group, uint8_t *player, uint8_t *facing, uint8_t *b0, uint8_t *level,
                                   uint8_t *f2b, uint8_t *b5, uint32_t *flag, uint16_t *pad, uint8_t *side)
{
    g_iso_SET(iso);
    uint8_t *u = id ? IPA(uint8_t *, ISO_UNITS, id) : NULL;
    if (!u)
        return 0;
    if (!set) {
        *type = P(uint32_t, u, 0xc);
        *x = P(uint16_t, u, 0x52);
        *y = P(uint16_t, u, 0x54);
        *group = P(uint8_t, u, 0x15);
        *player = P(uint8_t, u, 0x14);
        *facing = P(uint8_t, u, 0x79);
        *level = P(uint8_t, u, 0x30);
        *f2b = P(uint8_t, u, 0x2b);
        *flag = P(uint32_t, u, 0x3e) >> 11 & 1;
        *b0 = *PP(uint8_t *, u, 0x3a1);
        *b5 = PP(uint8_t *, u, 0x3a1)[5];
        *pad = P(uint16_t, u, 0x108);
        *side = P(uint8_t, u, 0x16);
        return 1;
    }
    if (P(uint8_t, u, 0x10) < 0x88 || P(uint8_t, u, 0x10) > 0x9f) {
        P(uint32_t, u, 0xc) = *type;
        P(uint16_t, u, 0x52) = *x;
        P(uint16_t, u, 0x54) = *y;
        P(uint8_t, u, 0x15) = *group;
        P(uint8_t, u, 0x14) = *player;
        P(uint8_t, u, 0x79) = *facing;
        P(uint8_t, u, 0x30) = *level;
        P(uint8_t, u, 0x2b) = *f2b;
        P(uint32_t, u, 0x3e) = (*flag & 1) << 11 | (P(uint32_t, u, 0x3e) & 0xfffff7ff);
        *PP(uint8_t *, u, 0x3a1) = *b0;
        PP(uint8_t *, u, 0x3a1)[5] = *b5;
        P(uint16_t, u, 0x108) = *pad;
        P(uint8_t, u, 0x16) = *side;
        if (P(int32_t, u, 0xc) < 0x40)
            SpriteReplaceCellRange(IP(void *, ISO_HSL), PP(void *, u, 8), PP(void *, u, 4), P(uint8_t, u, 0x79), 0, 1);
        return 1;
    }
    int forward = 1;
    for (uint32_t k = id; k;) {
        uint8_t *q = IPA(uint8_t *, ISO_UNITS, k);
        P(uint8_t, q, 0x15) = *group;
        P(uint8_t, q, 0x14) = *player;
        P(uint8_t, q, 0x30) = *level;
        P(uint8_t, q, 0x2b) = *f2b;
        P(uint32_t, q, 0x3e) = (P(uint32_t, q, 0x3e) & 0xfffff7ff) | (*flag & 1) << 11;
        *PP(uint8_t *, q, 0x3a1) = *b0;
        PP(uint8_t *, q, 0x3a1)[5] = *b5;
        if (forward) {
            if (!P(int16_t, q, 0xf6)) {
                forward = 0;
                k = P(uint16_t, u, 0xf8);
            } else {
                k = P(uint16_t, q, 0xf6);
            }
        } else {
            k = P(uint16_t, q, 0xf8);
        }
    }
    return 1;
}

/* 0x100e1059: the AI's interface set up: only takes the state */
void __stdcall AIAPIInitArnoldC(uint8_t *iso) { g_iso_SET(iso); }

/* 0x100d2ca0: the popup menu taken down: its state (+0xdad0-+0xdaec, +0xdab6, +0xdaf0)
 * cleared and its resource (+0xdaba) unloaded. Not reached by a test. */
void __stdcall IsoDeInitPopupMenuC(uint8_t *iso)
{
    g_iso_SET(iso);
    for (int off = 0xdad0; off <= 0xdae8; off += 4)
        I(uint32_t, off) = 0;
    I(uint32_t, 0xdab6) = 0;
    RtUnload(IP(void *, ISO_APP), I(uint32_t, 0xdaba));
    I(uint32_t, 0xdaba) = 0;
    I(uint32_t, 0xdaf0) = 0;
}
