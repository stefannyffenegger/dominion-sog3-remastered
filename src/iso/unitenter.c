/* The game logic, 0x100beffa-0x100bf611: a unit (a reinforcement, a script's unit) entering
 * the map from outside its edge. Not reached by a test. */
#include "iso_core.h"
#include "unitrel.h"
#include "pathrelease.h"
#include "pathnodes.h"
#include "pathlink.h"
#include "unitfollow.h"
#include "unitsettarget.h"
#include "patrollegs.h"
#include "unitenter.h"
#include "platform.h"

#define NODE(k) (IP(uint8_t *, 0x1984) + (k) * 0x12)

/* 0x100beffa: whether the cell of (x, y) is taken for unit `u`: another cell than its own
 * (+0x56), holding a unit that is not a bridge, and none of the flags 12, 13 and 14 */
int32_t __cdecl entry_cell_taken(uint8_t *u, int32_t x, uint32_t y)
{
    int cx = x, cy = (int)y, a, b;
    int32_t c = IsoVTilePos(g_iso, &cx, &cy, &a, &b);
    uint32_t f = IP(uint32_t *, 0x1934)[c];
    return P(int32_t, u, 0x56) != c && (f >> 16 & 0xfff) && !(f >> 13 & 1) && !(f >> 12 & 1) && !(f >> 14 & 1) &&
           !id_is_bridge((int16_t)(f >> 16 & 0xfff));
}

/* 0x100bf0c2: unit `id` comes in at `from` (+0x10e bit 6 while it does) facing `to`, which
 * is moved sideways (by 32 and 64 for facings 0 and 4, by 64 and 128 for 2 and 6) to a free
 * cell when taken. Its path: a vector to `to`, a second one there, a third to `then` (+0x70),
 * linked, followed (+0x119/+0x11b; an earlier path released); no target, bit 14 off ("Error
 * in SetEnterMap - No more vectors" to the debug output when none is free) */
void __cdecl unit_entry_point(uint32_t id, int16_t *from, int16_t *to, int16_t *then)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, (int16_t)id);
    P(uint32_t, u, 0x10e) |= 0x40;
    P(int16_t, u, 0x52) = from[0];
    P(int16_t, u, 0x54) = from[1];
    P(uint8_t, u, 0x79) = leg_direction_i(P(int16_t, u, 0x52), P(int16_t, u, 0x54), to[0], to[1]);
    int16_t x = to[0], y = to[1];
    if (entry_cell_taken(u, x, (uint32_t)(int32_t)y) == 1) {
        uint8_t f = P(uint8_t, u, 0x79);
        if (f == 0 || f == 4) {
            static const int16_t dy[4] = {-0x20, 0x20, -0x40, 0x40};
            int i;
            for (i = 0; i < 4; i++) {
                y = (int16_t)(to[1] + dy[i]);
                if (entry_cell_taken(u, x, (uint32_t)(int32_t)y) != 1)
                    break;
            }
            if (i == 4)
                y = to[1];
            P(int16_t, u, 0x54) = y;
        } else if (f == 2 || f == 6) {
            static const int16_t dx[4] = {-0x40, 0x40, -0x80, 0x80};
            int i;
            for (i = 0; i < 4; i++) {
                x = (int16_t)(to[0] + dx[i]);
                if (entry_cell_taken(u, x, (uint32_t)(int32_t)y) != 1)
                    break;
            }
            if (i == 4)
                x = to[0];
            P(int16_t, u, 0x52) = x;
        }
    }
    int32_t a = vector_new(P(uint8_t, u, 0x14), (uint8_t)P(int32_t, u, 0xc));
    if (a < 0) {
        plat_debug_print((const char *)ORIG_PTR(0x10158510));
        return;
    }
    P(int16_t, NODE(a), 4) = x;
    P(int16_t, NODE(a), 6) = y;
    P(uint8_t, NODE(a), 9) = P(uint8_t, u, 0x79);
    P(uint16_t, NODE(a), 10) |= 0x100;
    unit_path_follow(id, a, 1);
    vector_link(a, -3, 1);
    if (P(int16_t, u, 0x119) > -1 || P(int16_t, u, 0x11b) > -1)
        path_release(id, -1, 1, 0);
    int32_t b = vector_new(P(uint8_t, u, 0x14), (uint8_t)P(int32_t, u, 0xc));
    if (b < 0) {
        plat_debug_print((const char *)ORIG_PTR(0x1015853c));
        return;
    }
    P(int16_t, NODE(b), 4) = x;
    P(int16_t, NODE(b), 6) = y;
    P(uint8_t, NODE(b), 8)++;
    vector_link(b, -3, 1);
    int32_t c = vector_new(P(uint8_t, u, 0x14), (uint8_t)P(int32_t, u, 0xc));
    if (c < 0) {
        plat_debug_print((const char *)ORIG_PTR(0x10158568));
        return;
    }
    P(int16_t, NODE(c), 4) = then[0];
    P(int16_t, NODE(c), 6) = then[1];
    P(uint8_t, NODE(c), 8)++;
    vector_link(c, -3, 1);
    vector_link(b, (int16_t)c, 1);
    P(int16_t, u, 0x70) = then[0];
    P(int16_t, u, 0x72) = then[1];
    P(int16_t, u, 0x11b) = (int16_t)b;
    P(int16_t, u, 0x119) = (int16_t)b;
    unit_set_target((uint16_t)id, 0);
    P(uint32_t, u, 0x10e) &= ~0x4000u;
}

/* 0x100d1dbc: the direction (`leg_direction`) from (x1, y1) to (x2, y2) given as ints. Not
 * reached by a test. */
uint8_t __cdecl leg_direction_i(int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    float a[2] = {(float)x1, (float)y1}, b[2] = {(float)x2, (float)y2};
    return leg_direction(a, b);
}
