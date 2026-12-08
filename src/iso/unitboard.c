/* The game logic, 0x100b9c83-0x100ba61f: a unit starting to board (or enter) another, and
 * getting out again, by a path (the vectors at iso+0x1984, 0x12 bytes: +0 the time, +4/+6 the point, +8 a
 * count, +9 the direction, +0xa flags, +0xe the next). */
#include "iso_core.h"
#include "unitorder.h"
#include "unitsettarget.h"
#include "pathnodes.h"
#include "pathappend.h"
#include "pathlink.h"
#include "shade.h"
#include "unitfollow.h"
#include "popupitem.h"
#include "view.h"
#include "debugtime.h"
#include "pathclear.h"
#include "pathrelease.h"
#include "waypath.h"
#include "playerinfo.h"
#include "unitboard.h"

#define VEC(k) (IP(uint8_t *, 0x1984) + (k) * 0x12)

static uint8_t *U(uint32_t id) { return IPA(uint8_t *, ISO_UNITS, id & 0xffff); }

/* 0x100b9c83: sends unit `id` to `target` to board it: a vector 5 pixels above the target
 * (or at the type's docking offset, +0xb0, for the facing in +0x10e bits 10-11), marked
 * (+0xa bit 8) and with the time `time`, ends the path, and a second one at the same point
 * follows it. The unit is marked as boarding (+0x10e bit 4, bit 16 = `enter`), heads for
 * the target (+0x70/+0x72), leaves the selection, and the target is marked (+0x112 bit 0).
 * A unit already boarding, or a target already taken, gives 0; a target that is gone
 * stops the unit. 1 when it goes (`unused` is not read) */
int32_t __cdecl board_start(uint32_t id, uint32_t target, int32_t enter, int32_t time, int32_t unused)
{
    (void)unused;
    uint8_t *u = U(id);
    if (!u || (P(uint32_t, u, 0x10e) >> 4 & 1))
        return 0;
    if (!U(target)) {
        unit_set_action(id, 0x1e, 1, 0);
        unit_set_target(id, 0);
        return 0;
    }
    if (P(uint8_t, U(target), 0x112) & 1)
        return 0;
    int32_t v = vector_new(P(uint8_t, u, 0x14), P(uint32_t, u, 0xc));
    if (v < 1)
        return 0;
    int16_t x, y;
    if (P(int32_t, PP(uint8_t *, U(id), 0x32), 0xb0)) {
        int32_t off[2];
        table_10150d68_get(0, (int16_t)(P(uint32_t, U(id), 0x10e) >> 10 & 3), off);
        x = (int16_t)(P(int16_t, U(target), 0x52) + (int16_t)off[0]);
        y = (int16_t)(P(int16_t, U(target), 0x54) + (int16_t)off[1]);
    } else {
        x = P(int16_t, U(target), 0x52);
        y = P(int16_t, U(target), 0x54);
    }
    P(int16_t, VEC(v), 4) = x;
    P(int16_t, VEC(v), 6) = (int16_t)(y - 5);
    P(uint16_t, VEC(v), 0xa) |= 0x100;
    P(uint32_t, u, 0x10e) |= 0x10;
    P(uint32_t, u, 0x10e) = (P(uint32_t, u, 0x10e) & 0xfffeffff) | ((uint32_t)enter & 1) << 16;
    if (P(int16_t, u, 0x113) > 0) {
        int32_t last = P(int16_t, u, 0x113);
        P(uint8_t, VEC(v), 8)++;
        while (P(int16_t, VEC(last), 0xe) > 0)
            last = P(int16_t, VEC(last), 0xe);
        P(uint8_t, VEC(v), 9) = (uint8_t)direction_between(P(int16_t, VEC(last), 4), P(int16_t, VEC(last), 6), x, y);
        P(int32_t, VEC(v), 0) = time;
        path_add_last(id, v);
        vector_link(v, -3, 1);
    } else {
        P(uint8_t, VEC(v), 9) = (uint8_t)direction_between(P(int16_t, u, 0x52), P(int16_t, u, 0x54), x, y);
        unit_path_follow(id, v, 1);
        vector_link(v, -3, 1);
    }
    int32_t w = vector_new(P(uint8_t, u, 0x14), P(uint32_t, u, 0xc));
    if (w != -1) {
        P(uint8_t, VEC(w), 8)++;
        P(int16_t, VEC(w), 4) = P(int16_t, VEC(v), 4);
        P(int16_t, VEC(w), 6) = P(int16_t, VEC(v), 6);
        path_append(id, w);
        if (P(int16_t, u, 0x11b) <= 0)
            P(int16_t, u, 0x11b) = P(int16_t, u, 0x119);
    }
    P(int16_t, u, 0x70) = P(int16_t, U(target), 0x52);
    P(int16_t, u, 0x72) = P(int16_t, U(target), 0x54);
    P(uint8_t, U(target), 0x112) |= 1;
    iso_debug_print();
    if (I(int32_t, 0xdaf0) && P(uint8_t, u, 0x2e))
        IsoHidePopupMenuC(g_iso);
    selection_remove(id & 0xffff, P(uint8_t, u, 0x14), 1);
    SpriteShow(IP(void *, 0x181e), PP(void *, u, 4), 0, 1);
    return 1;
}

/* 0x100ba274: unit `id` gets out of `carrier` and walks to (x, y): its path is cleared, it
 * appears 5 pixels above the carrier, and a marked vector (+0xa bit 8, with the time `time`
 * when it had a path) ends a path there, followed by a second one at the same point. It is
 * marked as getting out (+0x10e bit 6; bit 15 cleared), targets the carrier, takes order 0
 * and action 0x1e. 0 when it is already getting out or no vector is free */
int32_t __cdecl unit_leave_vehicle(uint32_t id, uint16_t carrier, int16_t x, int16_t y, uint32_t time)
{
    uint8_t *u = U(id);
    if (!u || (P(uint32_t, u, 0x10e) >> 6 & 1))
        return 0;
    unit_path_clear(id);
    unit_saved_path_clear(id);
    path_release(id, -1, 1, 0);
    saved_path_drop(id, 1);
    int32_t v = vector_new(P(uint8_t, u, 0x14), P(uint32_t, u, 0xc));
    if (v < 1)
        return 0;
    P(int16_t, u, 0x52) = P(int16_t, U(carrier), 0x52);
    P(int16_t, u, 0x54) = (int16_t)(P(int16_t, U(carrier), 0x54) - 5);
    P(int16_t, VEC(v), 4) = x;
    P(int16_t, VEC(v), 6) = y;
    P(uint16_t, VEC(v), 0xa) |= 0x100;
    P(uint8_t, VEC(v), 9) = (uint8_t)direction_between(P(int16_t, u, 0x52), P(int16_t, u, 0x54), x, y);
    unit_set_target(id, carrier);
    P(uint32_t, u, 0x10e) |= 0x40;
    if (P(int16_t, u, 0x113) > 0) {
        P(uint8_t, VEC(v), 8)++;
        path_add_last(id, v);
        P(uint32_t, VEC(v), 0) = time;
        vector_link(v, -3, 1);
    } else {
        unit_path_follow(id, v, 1);
        vector_link(v, -3, 1);
    }
    int32_t w = vector_new(P(uint8_t, u, 0x14), P(uint32_t, u, 0xc));
    if (w != -1) {
        P(uint8_t, VEC(w), 8)++;
        P(int16_t, VEC(w), 4) = P(int16_t, VEC(v), 4);
        P(int16_t, VEC(w), 6) = P(int16_t, VEC(v), 6);
        path_append(id, w);
        if (P(int16_t, u, 0x11b) <= 0)
            P(int16_t, u, 0x11b) = P(int16_t, u, 0x119);
    }
    P(int16_t, u, 0x70) = x;
    P(int16_t, u, 0x72) = y;
    unit_order(id, 0, 1, 0);
    unit_set_flag_2a(u, 0);
    if (P(uint8_t, u, 0x2d) > 1)
        P(uint8_t, u, 0x2d) = 2;
    P(uint32_t, u, 0x56) = 0;
    P(uint32_t, u, 0x10e) &= 0xffff7fff;
    unit_set_action(id, 0x1e, 1, 0);
    return 1;
}
