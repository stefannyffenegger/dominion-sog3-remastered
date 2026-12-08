/* The game logic, 0x100c5c27-0x100c608b and 0x100c67e7-0x100c6bd6: drawing the vehicles
 * of types 0x28 and on (their "draw" handler, 0x101545c0 + type * 0x44). The sprite's cels
 * come from the type's animation (+8) by frame: the base frame +0x145, and the frame for
 * the facing in cel range 0xe. */
#include "iso_core.h"
#include "vehdraw.h"

#define MSG ((uint32_t *)ORIG_PTR(0x10157288))

/* 0x100c697c: a type 0x2c-0x2f unit's turret (+0x82) moves by its state (+0x7e): 2
 * raises it to 5 every other tick, then 1; 3 lowers it to 0 every other tick, then 0; 4
 * jumps it to 8, then 5; 5 lowers it to 6 every fourth tick, then 1. A change marks the unit
 * for redrawing (+0x2d = 2, unless 4). The turret's step, or 0 for other units */
int32_t __cdecl veh_turret_tick(uint32_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (!u || P(int32_t, u, 0xc) < 0x2c || P(int32_t, u, 0xc) > 0x2f)
        return 0;
    switch (P(uint32_t, u, 0x7e)) {
    case 2:
        if (P(int16_t, u, 0x82) < 5) {
            if (I(uint8_t, 0x17dd) & 2) {
                P(int16_t, u, 0x82)++;
                if (P(uint8_t, u, 0x2d) != 4)
                    P(uint8_t, u, 0x2d) = 2;
            }
        } else {
            P(uint32_t, u, 0x7e) = 1;
        }
        break;
    case 3:
        if (P(int16_t, u, 0x82) < 1)
            P(uint32_t, u, 0x7e) = 0;
        else if (I(uint8_t, 0x17dd) & 2)
            P(int16_t, u, 0x82)--;
        break;
    case 4:
        if (P(int16_t, u, 0x82) < 8) {
            P(int16_t, u, 0x82) = 8;
            if (P(uint8_t, u, 0x2d) != 4)
                P(uint8_t, u, 0x2d) = 2;
        } else {
            P(uint32_t, u, 0x7e) = 5;
        }
        break;
    case 5:
        if (P(int16_t, u, 0x82) < 6) {
            P(uint32_t, u, 0x7e) = 1;
        } else if (!(I(uint8_t, 0x17dd) & 3)) {
            P(int16_t, u, 0x82)--;
            if (P(uint8_t, u, 0x2d) != 4)
                P(uint8_t, u, 0x2d) = 2;
        }
        break;
    }
    return P(int16_t, u, 0x82);
}

/* 0x100c6b6f: the turret facing (+0x82) of a type 0x2c-0x2f unit, else 0 */
int32_t __cdecl veh_turret_dir(uint32_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (!u || P(int32_t, u, 0xc) < 0x2c || P(int32_t, u, 0xc) > 0x2f)
        return 0;
    return P(int16_t, u, 0x82);
}

/* 0x100c67e7: unit `id`'s record +0x36 takes its frame's offset pair from the table at
 * iso+0x1964 (by type - 0x28 and the base frame +0x145): at +8/+0xc, or at +0x10/+0x14
 * when it is selected; the other pair is cleared (`unused` is not read) */
void __cdecl veh_offsets_set(uint32_t id, uint32_t unused, int32_t selected)
{
    (void)unused;
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (!u)
        return;
    int32_t row = P(int32_t, u, 0xc) - 0x28;
    uint8_t *t = IP(uint8_t *, 0x1964);
    uint8_t *e = PP(uint8_t *, t, 0) + P(uint16_t, u, 0x145) * 8 + P(int32_t, t, 0x2c) * row * 8;
    uint8_t *r = PP(uint8_t *, u, 0x36);
    if (!selected) {
        P(uint32_t, r, 0x10) = 0;
        P(uint32_t, r, 0x14) = 0;
        P(uint32_t, r, 8) = P(uint32_t, e, 0);
        P(uint32_t, r, 0xc) = P(uint32_t, e, 4);
    } else {
        P(uint32_t, r, 8) = 0;
        P(uint32_t, r, 0xc) = 0;
        P(uint32_t, r, 0x10) = P(uint32_t, e, 0);
        P(uint32_t, r, 0x14) = P(uint32_t, e, 4);
    }
}

/* 0x100c5c27: draws vehicle `id` (not while it is unchanged, +0x2d = 1, in single player):
 * its level (y + 10000), its flip (+0x159 when +0x10e bit 8), its base frame into cel 0,
 * and the facing frame into cel 0xe: for poses 0x26/0x27 (types 0x2c-0x2f the base frame,
 * else the type's +0x90 + 0x60 + +0x157, or + +0x156 - +0x157 for 0x27; +0x7c cleared),
 * else in a network game +0x90 + +0x7c * 2 (+1 with +0x193 bit 4), or for types 0x2c-0x2f
 * +0x90 + +0x7c * 9 + the turret's step (0x101589b0), and in single player +0x90 / 8 +
 * +0x79 + 1. Then its position, and its selection box (+0x2e: green for its own player,
 * the other colour otherwise, with its health bar frame +0x8c by +0x159) or none; a fresh
 * unit (+0x2d = 2) is marked unchanged after the third game tick */
void __cdecl veh_draw(uint32_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    int32_t level = P(int16_t, u, 0x54) + 10000, cel = -1;
    if (P(uint8_t, u, 0x2d) == 1 && I(int32_t, 0x154))
        return;
    if (P(int16_t, u, 0x66) != level) {
        P(int16_t, u, 0x66) = (int16_t)level;
        SpriteSetLevel(IP(void *, 0x181e), PP(void *, u, 4), level);
    }
    SpriteSetRedraw(IP(void *, 0x181e), PP(void *, u, 4), 0, 0);
    if (P(uint32_t, u, 0x10e) >> 8 & 1)
        SpriteSetFlip(IP(void *, 0x181e), PP(void *, u, 4), P(uint8_t, u, 0x159) == 1, 0);
    SpriteReplaceCellRange(IP(void *, 0x181e), PP(void *, u, 8), PP(void *, u, 4), P(uint16_t, u, 0x145), 0, 1);
    MSG[1] = 0;
    uint8_t *type = PP(uint8_t *, u, 0x32);
    int turret_type = P(int32_t, u, 0xc) >= 0x2c && P(int32_t, u, 0xc) <= 0x2f;
    if (P(uint8_t, u, 0x147) == 0x26 || P(uint8_t, u, 0x147) == 0x27) {
        if (turret_type)
            cel = P(uint16_t, u, 0x145);
        else if (P(uint8_t, u, 0x147) == 0x26)
            cel = P(int32_t, type, 0x90) + P(uint8_t, u, 0x157) + 0x60;
        else
            cel = (P(uint8_t, u, 0x156) - P(uint8_t, u, 0x157)) + P(int32_t, type, 0x90) + 0x60;
        P(uint8_t, u, 0x7c) = 0;
    } else {
        if (!I(int32_t, 0x154)) {
            int32_t v = P(int32_t, type, 0x90);
            cel = (v / 8) + P(uint8_t, u, 0x79) + 1;
        } else if (turret_type) {
            cel = P(uint8_t, u, 0x7c) * 9 + P(int32_t, type, 0x90);
            cel += G(int32_t, 0x101589b0 + veh_turret_dir(id) * 4);
        } else {
            cel = P(uint8_t, u, 0x7c) * 2 + P(int32_t, type, 0x90);
            if (P(uint16_t, u, 0x193) >> 4 & 1)
                cel++;
        }
        veh_offsets_set(id, (uint32_t)cel, P(uint8_t, u, 0x2e));
    }
    SpriteReplaceCellRange(IP(void *, 0x181e), PP(void *, u, 8), PP(void *, u, 4), (uint32_t)cel, 0xe, 1);
    SpriteSetPosition(IP(void *, 0x181e), PP(void *, u, 4), P(int16_t, u, 0x52), P(int16_t, u, 0x54), 0);
    MSG[2] = 0xe;
    if (P(uint8_t, u, 0x2e)) {
        MSG[1] = (P(uint8_t, u, 0x14) != I(uint32_t, 0x1b65)) + 1;
        MSG[2] = 0;
        MSG[3] = 0xe;
        MSG[4] = (uint32_t)(int32_t)P(int16_t, u, 0x8c + P(uint8_t, u, 0x159) * 2);
    } else {
        MSG[3] = 0xffffffff;
        MSG[4] = 0xffffffff;
    }
    MSG[5] = (I(uint8_t, 0xeea) & 8) ? 0xb : 0xffffffff;
    SpriteSendMessage(IP(void *, 0x181e), PP(void *, u, 4), 8, MSG);
    if (P(uint8_t, u, 0x2d) == 2 && I(uint32_t, 0x17dd) > 2)
        P(uint8_t, u, 0x2d) = 1;
}
