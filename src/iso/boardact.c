/* The game logic, 0x100bc3cd-0x100bca4c: a unit boarding another, under action 0x41 (going
 * to it) and 0x42 (at it); action 0x43 is the boarding itself. */
#include "iso_core.h"
#include "sector.h"
#include "unitstand.h"
#include "playerinfo.h"
#include "shade.h"
#include "unitfacing.h"
#include "unitmove.h"
#include "unitorder.h"
#include "pathnodes.h"
#include "boardact.h"

#define VEC(k) (IP(uint8_t *, 0x1984) + (k) * 0x12)

static uint8_t *U(uint32_t id) { return IPA(uint8_t *, ISO_UNITS, id & 0xffff); }
static int32_t iabs(int32_t v) { return v < 0 ? -v : v; }

/* stops unit `u` (`id`) going for its target */
static int32_t board_give_up(uint32_t id, uint8_t *u)
{
    unit_end_attack(id, 1);
    P(uint32_t, u, 0x3e) &= 0xffffefff;
    return 0;
}

/* whether `u`'s path is down to its last vector (+0x1cd bit 3, +0x119 = +0x11b, no next) */
static int32_t at_path_end(uint8_t *u)
{
    return (P(uint16_t, u, 0x1cd) >> 3 & 1) && P(int16_t, u, 0x119) > 0 && P(int16_t, u, 0x119) == P(int16_t, u, 0x11b) &&
           P(int16_t, VEC(P(int16_t, u, 0x11b)), 0xe) < 1;
}

/* 0x100bc3cd, action 0x41: unit `id` makes for `target` (at its docking point, type +0xb0,
 * for the facing in +0x10e bits 10-11). A friendly target (own or allied) that is not
 * marked (+0x3e bit 12) and has full health is not boarded. While it is further from the
 * point than from the target it moves there (action 0x42 when the move is made or the path
 * is at its end); once closer it leaves its cell mark (+0x5a: bit 28-29 of +0x10e among the
 * cell's bits 4-7) and boards (action 0x43). In a network game only the unit's owner does
 * this. 0 when it gives up */
int32_t __cdecl board_approach(uint32_t id, uint32_t target)
{
    uint8_t *u = U(id), *t = U(target);
    if (!u || (I(int32_t, 0x175) && !unit_is_local(id)))
        return 1;
    if (!t)
        return board_give_up(id, u);
    if ((P(uint8_t, t, 0x14) == P(uint8_t, u, 0x14) ||
         ((1 << (P(uint8_t, t, 0x14) & 0x1f)) & I(uint8_t, P(uint8_t, u, 0x14) * ISO_PLAYER_SIZE + 0x1ba0))) &&
        !(P(uint32_t, t, 0x3e) >> 12 & 1) && (int16_t)unit_max_health(t, 0) == P(int16_t, t, 0xd6))
        return board_give_up(id, u);
    P(uint32_t, u, 0x10e) |= 1;
    int32_t px, py;
    if (P(int32_t, PP(uint8_t *, u, 0x32), 0xb0)) {
        int32_t off[2];
        table_10150d68_get(0, (int16_t)(P(uint32_t, u, 0x10e) >> 10 & 3), off);
        px = P(int16_t, t, 0x52) + (int16_t)off[0];
        py = P(int16_t, t, 0x54) + (int16_t)off[1];
    } else {
        px = P(int16_t, t, 0x52);
        py = P(int16_t, t, 0x54);
    }
    int32_t dir = 0;
    unit_faces_unit(id, target, &dir);
    int32_t dx = iabs(P(int16_t, t, 0x52) - P(int16_t, u, 0x52)), dy = iabs(P(int16_t, t, 0x54) - P(int16_t, u, 0x54));
    int32_t ex = iabs(P(int16_t, t, 0x52) - px), ey = iabs(P(int16_t, t, 0x54) - py);
    if (ey + ex <= dy + dx) {
        int32_t moved = 1;
        if (!I(int32_t, 0x175) || unit_is_local(id))
            moved = unit_move_order(id, (int16_t)px, (int16_t)py, 2, 0, 0, 1, 0, 0, 1);
        if (moved > 0 || at_path_end(u)) {
            P(uint8_t, u, 0x195) |= 2;
            unit_set_action(id, 0x42, 1, 0);
        }
        return 1;
    }
    if (P(int32_t, u, 0x5a)) {
        uint32_t *c = IP(uint32_t *, 0x1934) + P(int32_t, u, 0x5a);
        *c = ((*c >> 4 & ~(1u << (P(uint32_t, u, 0x10e) >> 28 & 3)) & 0xf) << 4) | (*c & 0xffffff0f);
        P(int32_t, u, 0x5a) = 0;
    }
    P(uint8_t, u, 0x195) &= 0xfd;
    unit_set_action(id, 0x43, 1, 0);
    return 1;
}

/* 0x100bc7df, action 0x42: once unit `id`'s path is down to its last vector, the path and
 * the move state are cleared (+0x1cd bits 1, 3, 7, 8 off, bit 4 on; +0x360/+0x362 0x8300);
 * a unit that is no longer moving (+0x1cd bit 3, +0x2a, a path) boards (action 0x43). A
 * target that is gone stops it (0) */
int32_t __cdecl board_arrive(uint32_t id, uint32_t target)
{
    uint8_t *u = U(id), *t = U(target);
    if (!u || (I(int32_t, 0x175) && !unit_is_local(id)))
        return 1;
    if (!t)
        return board_give_up(id, u);
    if (at_path_end(u)) {
        vector_free(P(uint16_t, u, 0x11b));
        P(int16_t, u, 0x119) = -1;
        P(int16_t, u, 0x11b) = P(int16_t, u, 0x119);
        P(uint32_t, u, 0x10e) &= 0xfdffffff;
        P(uint8_t, u, 0x177) = 0xff;
        P(uint32_t, u, 0x16f) = 0;
        P(uint8_t, u, 0x2a) = 0;
        P(int16_t, u, 0x70) = P(int16_t, u, 0x52);
        P(int16_t, u, 0x72) = P(int16_t, u, 0x54);
        P(uint16_t, u, 0x1cd) |= 0x10;
        P(uint16_t, u, 0x1e7) = 0;
        P(uint16_t, u, 0x1cd) &= 0xfff7;
        P(uint32_t, u, 0x1cf) = 0;
        P(uint16_t, u, 0x1cd) &= 0xfffd;
        P(uint16_t, u, 0x360) = 0x8300;
        P(uint16_t, u, 0x362) = 0x8300;
        P(uint16_t, u, 0x1cd) &= 0xff7f;
        P(uint16_t, u, 0x1cd) &= 0xfeff;
    }
    if (!(P(uint16_t, u, 0x1cd) >> 3 & 1) && !P(uint8_t, u, 0x2a) && P(int16_t, u, 0x119) < 1) {
        P(uint8_t, u, 0x195) &= 0xfd;
        unit_set_action(id, 0x43, 1, 0);
    }
    return 1;
}
