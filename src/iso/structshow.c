/* The game logic, 0x100ed2ba-0x100ed918: the animation of a structure's top object and overlay. */
#include "iso_core.h"
#include "structshow.h"
#include "playerinfo.h"
#include "imports.h"

#define HSL I(uint32_t, 0x181e)
#define MSG(off) G(int32_t, 0x101572c0 + (off))
#define MSG_PTR ORIG_PTR(0x101572c0)
#define res_get ((uint32_t *(__cdecl *)(uint32_t, uint32_t))imp_RtGetResource)
#define sprite_empty ((void(__stdcall *)(uint32_t, uint32_t))imp_SpriteEmptyQueue)
#define sprite_send ((void(__stdcall *)(uint32_t, uint32_t, int32_t, void *))imp_SpriteSendMessage)
#define sprite_post ((void(__stdcall *)(uint32_t, uint32_t, int32_t, void *))imp_SpritePostMessage)
#define sprite_process ((void(__cdecl *)(uint32_t, uint32_t, int32_t))imp_SpriteSetProcessMsgs)
#define sprite_hide ((void(__stdcall *)(uint32_t, uint32_t, int32_t))imp_SpriteHide)
#define OBJ_INFO(k, off)                                                                     \
    P(int32_t, PP(uint8_t *, IP(uint8_t *, 0x1930), 0), P(int32_t, IP(uint8_t *, 0x1930), 0x2c) * (k) * 4 + (off))

/* 0x100ed6fc: a structure of more than one level shows (`on`) or hides its overlay object
 * (+0x24): it plays through once, then holds for the time of the structure's type
 * (table iso+0x1980) and repeats */
void __cdecl structure_overlay(uint32_t id, int32_t on)
{
    if (!I(int32_t, 0x11c))
        return;
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (P(uint8_t, u, 0x30) <= 1 || P(int32_t, u, 0x24) == -1)
        return;
    uint8_t *rec = IP(uint8_t *, 0x192c) + P(int32_t, u, 0x24) * 0x12;
    uint32_t s = res_get(I(uint32_t, 0x180e), P(uint32_t, rec, 0))[1];
    if (!s)
        return;
    sprite_empty(HSL, s);
    if (!on) {
        sprite_hide(HSL, s, 1);
        return;
    }
    sprite_send(HSL, s, 1, ORIG_PTR(0x10157334));
    uint32_t kind = P(uint16_t, IP(uint8_t *, 0x192c) + P(int32_t, u, 0x24) * 0x12, 8);
    MSG(4) = 0;
    MSG(8) = OBJ_INFO(kind, 4) - 1;
    MSG(0xc) = OBJ_INFO(kind, 8);
    sprite_post(HSL, s, 4, MSG_PTR);
    sprite_post(HSL, s, 1, ORIG_PTR(0x10157324));
    G(int32_t, 0x1015734c) = P(int32_t, PP(uint8_t *, IP(uint8_t *, 0x1980), 0),
                               P(int32_t, IP(uint8_t *, 0x1980), 0x2c) * (P(int32_t, u, 0xc) - 0x40) * 4 + 8);
    sprite_post(HSL, s, 2, ORIG_PTR(0x10157348));
    sprite_post(HSL, s, 4, ORIG_PTR(0x10157338));
}

/* whether the unit's health is above the share where its top stops */
static int working(uint8_t *u)
{
    return (int16_t)unit_health_share(u, 0) < P(int16_t, u, 0xd6);
}

/* mode 0: the top starts turning from its first frame */
static void top_start(uint32_t id, uint8_t *u, uint32_t s, uint32_t kind)
{
    if (!working(u))
        return;
    sprite_process(HSL, s, 1);
    if (P(int32_t, u, 0x10) == 0x5c &&
        (P(int32_t, u, 0xfa) < 0 || I(uint8_t, 0x10ab + P(int32_t, u, 0xfa) * 43) != 2))
        return;
    sprite_send(HSL, s, 1, ORIG_PTR(0x10157334));
    MSG(4) = 0;
    MSG(8) = OBJ_INFO(kind, 4) - 1;
    MSG(0xc) = OBJ_INFO(kind, 8);
    sprite_post(HSL, s, 4, MSG_PTR);
    sprite_post(HSL, s, 4, ORIG_PTR(0x10157338));
    structure_overlay(id, 1);
}

/* mode 1: the top winds down from where it is, slower each round, and stops at its last frame */
static void top_stop(uint32_t id, uint8_t *u, uint32_t s, uint32_t kind)
{
    if (!working(u))
        return;
    sprite_process(HSL, s, 1);
    uint32_t last = (uint32_t)(OBJ_INFO(kind, 4) - 1), cur = P(uint32_t, (uint8_t *)(uintptr_t)s, 0x74);
    uint32_t next = cur + 1 > last ? 0 : cur + 1;
    MSG(4) = (int32_t)cur;
    MSG(8) = (int32_t)cur;
    MSG(0xc) = 0;
    sprite_send(HSL, s, 4, MSG_PTR);
    MSG(4) = (int32_t)next;
    MSG(8) = (int32_t)last;
    MSG(0xc) = OBJ_INFO(kind, 8);
    MSG(0xc) += MSG(0xc) / 2;
    sprite_post(HSL, s, 4, MSG_PTR);
    MSG(4) = 0;
    MSG(8) = (int32_t)last;
    MSG(0xc) += MSG(0xc) / 2;
    sprite_post(HSL, s, 4, MSG_PTR);
    MSG(4) = (int32_t)last;
    MSG(8) = (int32_t)last;
    MSG(0xc) = 0;
    sprite_post(HSL, s, 4, MSG_PTR);
    structure_overlay(id, 0);
}

/* 0x100ed2ba: sets structure `id`'s top object (+0x1c) going (mode 0), winding down (1) or
 * stopped (2). A refinery's top only turns while its slot is in state 2. 0 without
 * animation (+0x11c), else 1 */
int32_t __cdecl structure_show(uint32_t id, int32_t mode)
{
    if (!I(int32_t, 0x11c))
        return 0;
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    int32_t obj = P(int32_t, u, 0x1c);
    if (obj == -1)
        return 1;
    uint8_t *rec = IP(uint8_t *, 0x192c) + obj * 0x12;
    uint32_t kind = P(uint16_t, rec, 8);
    uint32_t s = res_get(I(uint32_t, 0x180e), P(uint32_t, rec, 0))[1];
    if (!s)
        return 1;
    sprite_empty(HSL, s);
    if (mode == 0) {
        top_start(id, u, s, kind);
    } else if (mode == 1) {
        top_stop(id, u, s, kind);
    } else if (mode == 2) {
        sprite_process(HSL, s, 0);
        sprite_send(HSL, s, 1, ORIG_PTR(0x10157324));
    }
    return 1;
}

#define DMSG(k) G(uint32_t, 0x10157288 + (k) * 4)

/* 0x100f1eb2 (a draw handler in one of the original's tables): a structure's sprite brought
 * up to date (unless it is a just-shown one with fog of war, +0x2d 1, not flagged +0x193
 * bit 4): its level (y + 10000), its frames (+0x145), and for one at work (+0x147 set and
 * not 0x14/0x16) the working frames from 0xc + the turret facing (doubled, plus one when
 * flagged, for kinds 0x44 and 0x4c), its place, and the shared draw message 0x10157288:
 * its overlay (0xe while working), for a selected one its health bar frame (+0x8c by
 * +0x159) and owner mark (1, plus 1 for another player's, plus 2 in a network game), and
 * the debug mark 0xb (+0xeea bit 3). An idle one loses +0xdc (unless +0x148 is 1) and the
 * bit 4. A shown one (+0x2d 2) is marked drawn after the first ticks. Not reached by a
 * test. */
void __cdecl structure_draw(uint32_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    int32_t level = P(int16_t, u, 0x54) + 10000;
    if (P(uint8_t, u, 0x2d) == 1 && !(P(uint16_t, u, 0x193) >> 4 & 1) && I(int32_t, 0x154))
        return;
    void *hsl = IP(void *, ISO_HSL);
    if (P(int16_t, u, 0x66) != level) {
        P(int16_t, u, 0x66) = (int16_t)level;
        SpriteSetLevel(hsl, PP(void *, u, 4), level);
    }
    SpriteReplaceCellRange(hsl, PP(void *, u, 8), PP(void *, u, 4), P(uint16_t, u, 0x145), 0, 1);
    DMSG(1) = 0;
    uint8_t st = P(uint8_t, u, 0x147);
    if (!st || st == 0x14 || st == 0x16) {
        if (P(uint8_t, u, 0x148) != 1)
            P(uint16_t, u, 0xdc) = 0;
        DMSG(2) = 0xffffffff;
        P(uint16_t, u, 0x193) &= 0xffef;
    } else {
        uint32_t first;
        if (P(int32_t, u, 0x10) == 0x44 || P(int32_t, u, 0x10) == 0x4c) {
            uint32_t f = (uint32_t)P(uint8_t, u, 0x7c) * 2;
            first = f + 0xc;
            if (P(uint16_t, u, 0x193) >> 4 & 1) {
                first = f + 0xd;
                if (P(uint8_t, u, 0x2d) == 1)
                    P(uint8_t, u, 0x2d) = 2;
            }
        } else {
            first = P(uint8_t, u, 0x7c) + 0xcu;
        }
        SpriteReplaceCellRange(hsl, PP(void *, u, 8), PP(void *, u, 4), first, 0xe, 1);
        DMSG(2) = 0xe;
    }
    DMSG(3) = DMSG(2);
    if (!P(uint8_t, u, 0x2e)) {
        DMSG(3) = 0xffffffff;
        DMSG(4) = 0xffffffff;
    } else {
        uint32_t other = P(uint8_t, u, 0x14) != I(uint32_t, 0x1b65);
        DMSG(2) = DMSG(1);
        DMSG(4) = (uint32_t)(int32_t)P(int16_t, u, 0x8c + P(uint8_t, u, 0x159) * 2);
        DMSG(1) = (I(int32_t, 0x175) ? 2u : 0u) + other + 1;
    }
    SpriteSetPosition(hsl, PP(void *, u, 4), P(int16_t, u, 0x52), P(int16_t, u, 0x54), 0);
    DMSG(5) = (I(uint8_t, 0xeea) & 8) ? 0xb : 0xffffffff;
    SpriteSendMessage(hsl, PP(void *, u, 4), 8, (const uint32_t *)ORIG_PTR(0x10157288));
    if (P(uint8_t, u, 0x2d) == 2 && !(P(uint16_t, u, 0x193) >> 4 & 1) && I(uint32_t, 0x17dd) > 2)
        P(uint8_t, u, 0x2d) = 1;
}
