/* The game logic, 0x100d99ca-0x100da072: a unit's distance to another and its facing
 * towards its target (facings 0-47, +0x7c). */
#include "iso_core.h"
#include "trig.h"
#include "unitaim.h"

#define crt_sqrt ORIG(long double(__cdecl *)(double), 0x100f4dd0)

static uint8_t *U(uint32_t id) { return I(uint8_t **, ISO_UNITS)[id & 0xffff]; }

/* 0x100d99ca: whether unit `id` is within `times` of its range (the range table iso+0x1990
 * by +0xe6, column 1; at least 0xe1) of unit `other`'s target point (+0x70/+0x72), or of
 * its place with +0x193 bit 6. The distance is kept in +0xc2 */
int32_t __cdecl unit_within(uint32_t id, uint32_t other, uint32_t times)
{
    uint8_t *u = U(id), *o = U(other);
    if (!u || !o)
        return 0;
    int32_t x = P(int16_t, o, 0x70), y = P(int16_t, o, 0x72);
    if (P(uint16_t, u, 0x193) >> 6 & 1) {
        x = P(int16_t, o, 0x52);
        y = P(int16_t, o, 0x54);
    }
    uint8_t *t = I(uint8_t *, 0x1990);
    int32_t range = P(int32_t, P(uint8_t *, t, 0), 4 + P(int32_t, t, 0x2c) * P(int16_t, u, 0xe6) * 4);
    if (range <= 0xe1)
        range = 0xe1;
    range *= (int32_t)(times & 0xffff);
    int32_t dx = P(int16_t, u, 0x52) - x, dy = P(int16_t, u, 0x54) - y;
    P(int32_t, u, 0xc2) = (int32_t)(int64_t)crt_sqrt((double)(dy * dy + dx * dx));
    return P(int32_t, u, 0xc2) <= range;
}

/* 0x100d9ead: the facing (`*want`) from unit `id` to its target (+0x17d); whether it faces
 * it, within `slack` steps when that is not 0. 0 without the target */
int32_t __cdecl unit_aim_target(uint32_t id, int32_t *want, int32_t slack)
{
    uint8_t *u = U(id);
    if (!u)
        return 0;
    uint8_t *t = I(uint8_t **, ISO_UNITS)[P(uint16_t, u, 0x17d)];
    if (!t)
        return 0;
    *want = iso_angle(g_iso, P(int16_t, t, 0x52) - P(int16_t, u, 0x52), P(int16_t, t, 0x54) - P(int16_t, u, 0x54)) / 0x4b;
    if (slack) {
        int32_t d = *want - P(uint8_t, u, 0x7c);
        if ((d < 0 ? -d : d) <= slack)
            return 1;
    }
    return P(uint8_t, u, 0x7c) == *want;
}

/* 0x100d9fa9: the way to turn from facing `from` to facing `to` (of 48): 1 or -1, the
 * shorter way; doubled with `fast` when they are 2-46 apart; 0 when they are the same */
int32_t __cdecl facing_turn(int32_t from, int32_t to, int32_t fast)
{
    int32_t r;
    if (to == from)
        return 0;
    if (from < 0x18)
        r = (from < to && to <= from + 0x18) ? 1 : -1;
    else
        r = (to < from && from - 0x18 <= to) ? -1 : 1;
    int32_t d = to - from;
    d = d < 0 ? -d : d;
    if (fast && d > 1 && d < 0x2f)
        r <<= 1;
    return r;
}
