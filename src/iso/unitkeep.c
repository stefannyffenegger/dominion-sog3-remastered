/* The game logic, 0x100dc1e7-0x100dc75c: whether a unit goes on attacking its target, and the
 * nearest threat to a player. */
#include "iso_core.h"
#include "unitaim.h"
#include "unitkeep.h"
#include "unitrange.h"
#include "aisquads.h"
#include "unitinfo.h"
#include "debugtime.h"
#include "platform.h"

#define UNITS(i) IPA(uint8_t *, ISO_UNITS, i)
#define S193(u) P(uint16_t, u, 0x193)
#define HW(u, off) (((uint32_t)(uintptr_t)(u) & 0xffff0000) | P(uint16_t, u, off))

/* 0x100dc1e7: whether unit `id` keeps its target. Normally yes, except a hovercraft target
 * out of range when +0x193 bit 8 is set. While following (bit 2): yes with bit 5, else while
 * it stays within twice its leash of the guard point (bit 3) or of the followed unit */
int32_t __cdecl unit_keeps_target(uint32_t id)
{
    uint8_t *u = UNITS(id & 0xffff);
    uint8_t *t = UNITS(P(uint16_t, u, 0x17d));
    if (!u || !t)
        return 0;
    if (!(S193(u) >> 2 & 1)) {
        if (P(int32_t, t, 0xc) >= 0x30 && P(int32_t, t, 0xc) <= 0x37 && (S193(u) >> 8 & 1) &&
            !unit_in_range(id, HW(u, 0x17d)))
            return 0;
        return 1;
    }
    if (S193(u) >> 5 & 1)
        return 1;
    if (S193(u) >> 3 & 1) {
        int32_t r = P(int32_t, PP(uint8_t *, IP(uint8_t *, 0x1990), 0),
                      P(int32_t, IP(uint8_t *, 0x1990), 0x2c) * P(int16_t, u, 0xe6) * 4 + 4) / 2;
        if (r <= 0xe1)
            r = 0xe1;
        return unit_near(id, r, P(int16_t, u, 0x187), P(int16_t, u, 0x189), 2) != 0;
    }
    return unit_within(id, HW(u, 0x1ab), 2) != 0;
}

/* 0x100dc3ca, "ISO_FindNearestThreat": the nearest unit that threatens player `player`
 * (from unit `id`'s player and place when there is one, else `player` and (x, y)): one
 * attacked by `player`'s units and not allied with the player, seen by it (+0x2f), placed
 * (+0x1b1), not of class 1 (+0x84), of type `type` (unless -1), not under action 0x23 and,
 * with `range`, within that of the point. With `mode` -1 its threat value (0x1004d14f), with
 * 0 its type value by the player's difficulty (+0x16), must reach `least` (if not 0); the
 * nearest by its last distance (+0xc2) wins. Its id, or 0 */
uint16_t __cdecl unit_find_threat(uint16_t id, uint32_t player, int32_t range, int32_t mode, int32_t least, int32_t type,
                                  int32_t x, int32_t y)
{
    uint8_t *u = UNITS(id);
    int32_t best = 9999999, floor = least ? least : -999999;
    uint16_t found = 0;
    uint32_t side = player;
    if (u) {
        side = P(uint8_t, u, 0x14);
        x = P(int16_t, u, 0x52);
        y = P(int16_t, u, 0x54);
    }
    uint32_t since = iso_time_ms();
    iso_debug_print();
    for (int32_t k = 0; k < I(int32_t, 0x1b43); k++) {
        uint8_t *t = UNITS(IP(int32_t *, 0xd67a)[k]);
        if (!t || !unit_attacked_by(t, player))
            continue;
        if ((1 << (P(uint8_t, t, 0x14) & 0x1f)) & I(uint8_t, side * ISO_PLAYER_SIZE + 0x1ba0))
            continue;
        if (!((1 << (side & 0x1f)) & P(uint8_t, t, 0x2f)) || P(int16_t, t, 0x1b1) < 0 || P(int32_t, t, 0x84) == 1)
            continue;
        if (type != -1 && P(int32_t, t, 0xc) >> 2 != type)
            continue;
        if (P(uint8_t, t, 0x196) == 0x23)
            continue;
        if (range && !unit_near(HW(t, 0x1cb), range, x, y, 1))
            continue;
        int32_t better;
        if (mode == -1)
            better = floor <= unit_tile_value(P(uint16_t, t, 0x1cb)) && P(int32_t, t, 0xc2) < best;
        else if (mode == 0)
            better = floor <= unit_type_field(HW(t, 0x1cb), P(uint8_t, t, 0x16)) && P(int32_t, t, 0xc2) < best;
        else
            better = P(int32_t, t, 0xc2) < best;
        if (better) {
            found = P(uint16_t, t, 0x1cb);
            best = P(int32_t, t, 0xc2);
        }
    }
    iso_debug_print();
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x10159410), since);
    return found;
}
