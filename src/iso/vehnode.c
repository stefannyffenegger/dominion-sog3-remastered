/* The game logic, 0x100c561e-0x100c5c27: the "moving" handler (0x101545d4 + type * 0x44)
 * of several vehicle types (0x22, 0x28 and on): a unit reaching the current node of its
 * path. */
#include "iso_core.h"
#include "tilepos.h"
#include "threatmap.h"
#include "pathnodes.h"
#include "unitorder.h"
#include "unitpose.h"
#include "sector.h"
#include "netpath.h"
#include "vehnode.h"

#define NODE(k) (IP(uint8_t *, 0x1984) + (k) * 0x12)

/* the order that ends pose `pose` */
static uint32_t stop_order(uint8_t pose)
{
    switch (pose) {
    case 1:
    case 4:
    case 6:
    case 0xe:
    case 0x10:
        return 0x11;
    case 2:
    case 3:
    case 5:
    case 0xd:
    case 0xf:
        return 0x12;
    case 0x17:
        return 0x1a;
    case 0x18:
        return 0x19;
    case 0x20:
    case 0x21:
    case 0x4c:
        return 0x4c;
    default:
        return 0;
    }
}

/* 0x100c561e: unit `id` has reached its current node (+0x113), whose cell gives up a mark
 * while +0xe113 is set. At the end of the path (-3, or none) the node is freed and the unit
 * stops (order 0 when it is at its leg's end, +0x6c/+0x6e, else the order ending its pose)
 * and sets flag bit 27 (0). Otherwise the next node becomes current; with `full` the leg's
 * ends, the direction and the time are taken from it, the unit's pose is worked out again
 * (flag bit 30: still moving) and, in a network game, its owner sends it. 1 when it moved
 * on */
int32_t __cdecl veh_next_node(uint32_t id, int32_t full)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (!u)
        return 0;
    if (P(int16_t, u, 0x113) > 0 && I(int32_t, 0xe113)) {
        int x = P(int16_t, NODE(P(int16_t, u, 0x113)), 4), a, b;
        uint32_t y = (uint32_t)P(int16_t, NODE(P(int16_t, u, 0x113)), 6);
        occ_cell_lower(IsoVTilePosC(g_iso, &x, &y, &a, &b), 2);
    }
    if (P(int16_t, u, 0x113) < 1 || P(int16_t, NODE(P(int16_t, u, 0x113)), 0xe) == -3) {
        vector_free(P(uint16_t, u, 0x113));
        P(int16_t, u, 0x113) = 0;
        if (P(int16_t, u, 0x6c) == P(int16_t, u, 0x52) && P(int16_t, u, 0x6e) == P(int16_t, u, 0x54))
            unit_order(id, 0, 1, 0);
        else
            unit_order(id, stop_order(P(uint8_t, u, 0x147)), 1, 0);
        P(uint32_t, u, 0x10e) |= 0x8000000;
        return 0;
    }
    int16_t k = P(int16_t, u, 0x113);
    int16_t n = P(int16_t, NODE(k), 0xe);
    if (n == -1 || n == -2 || n < 1)
        return 0;
    if (full) {
        P(int16_t, u, 0x68) = P(int16_t, NODE(k), 4);
        P(int16_t, u, 0x6a) = P(int16_t, NODE(k), 6);
    }
    P(int16_t, u, 0x113) = n;
    vector_free((uint16_t)k);
    if (full) {
        P(int16_t, u, 0x6c) = P(int16_t, NODE(n), 4);
        P(int16_t, u, 0x6e) = P(int16_t, NODE(n), 6);
        P(uint8_t, u, 0x7a) = P(uint8_t, NODE(n), 9);
        P(int32_t, u, 0x149) = P(int32_t, NODE(n), 0);
        uint8_t flip;
        int32_t moving;
        uint32_t pose = unit_pose(id, P(uint8_t, u, 0x147), (uint16_t)P(int16_t, u, 0x113), P(uint8_t, u, 0x79),
                                  P(uint8_t, u, 0x7a), u + 0x7b, P(uint8_t, u, 0x79) != P(uint8_t, u, 0x7a), &flip, &moving);
        unit_order(id, pose, 1, 0);
        P(uint32_t, u, 0x10e) = (P(uint32_t, u, 0x10e) & 0xbfffffff) | ((uint32_t)moving & 1) << 30;
        if (I(int32_t, 0x175) && unit_is_local_u(u))
            net_send_waypoint(id & 0xffff);
    }
    return 1;
}
