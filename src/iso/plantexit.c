/* The game logic, 0x100e761b-0x100e83f5: a plant's way out, a unit coming out of its plant. */
#include "iso_core.h"
#include "sector.h"
#include "spot.h"
#include "unitmove.h"
#include "unitorder.h"
#include "unitsettarget.h"
#include "plantexit.h"
#include "combat.h"
#include "groups.h"
#include "tilepos.h"
#include "maptiles.h"
#include "vecscore.h"
#include "crt.h"

/* the direction step table: dx, dy for even rows, then odd ones, 4 bytes a direction. The
 * original reads it with directions past 7 and below 0 too, so this is a raw pointer. */
#define STEPS ((const int8_t *)ORIG_PTR(0x1013b468))
#define SDX(d, row) STEPS[PTR32_OFF((d) * 4 + ((row) & 1) * 2)]
#define SDY(d, row) STEPS[PTR32_OFF((d) * 4 + ((row) & 1) * 2 + 1)]
#define OCC(x, y) IP(uint32_t *, 0x1934)[((uint32_t)(y) << (I(uint8_t, 0x1aa0) & 0x1f)) + (x)]

/* 0x100e761b: a way out of plant `plant` from the map point (*x, *y): up to `tries` rays
 * from the plant's cell, starting in direction *dir and turning by `turn` each time
 * (*dir is left at the last one; it is not kept within 0-7). Each ray walks over the
 * plant's own cells (and free ones), and stops at the first cell without bits 12 and 13
 * once it has gone past them, or at a cell of another object, or a wall (bits 8-11; with
 * `pads`, only a full wall) without bits 12/13, which spoils the ray. The first try takes
 * the cell where the ray stops, the second one step to the side (direction - 2), the third
 * one step to the other side (direction + 2; direction 7 takes no step, a quirk of the
 * table). The cell must be on the map, free (bits 0, 1, 3, the object, bit 12; walls only
 * with `pads`): *x, *y become its centre on screen and it is marked when the tile marks
 * are shown. The result is 0, or with `pads` the first of the four sides without a wall
 * (bits 8-11 and 4-7), or -1 when nothing is found. `unused` is not read. */
int32_t __cdecl plant_exit_point(uint32_t plant, int32_t *x, int32_t *y, int32_t *dir, int tries, int turn,
                                 int unused, int pads)
{
    int sx = *x, sy, ty;
    uint32_t py = (uint32_t)*y;
    (void)unused;
    IsoVTilePosC(g_iso, &sx, &py, &sy, &ty);
    uint8_t first = (uint8_t)*dir;
    for (int pass = 0; pass < 3; pass++) {
        *dir = first;
        for (int k = 0; k < tries; k++, *dir += turn) {
            int cx = sx + SDX(*dir, py);
            int cy = (int)py + SDY(*dir, py);
            int spoilt = 0, off = 0, past = -1;
            uint32_t c;
            /* the original tests the first cell against the map here, then forgets it */
            while (past != 0 && !off) {
                c = OCC(cx, cy);
                uint32_t obj = c >> 16 & 0xfff;
                int wall;
                if ((!(c >> 3 & 1) && !obj) || obj == (plant & 0xffff)) {
                    wall = pads ? ((c >> 8 & 0xf) == 0xf) : (int)(c >> 8 & 0xf);
                    if (!wall)
                        goto walk;
                }
                if (!(c >> 12 & 1) && !(c >> 13 & 1)) {
                    spoilt = 1;
                    break;
                }
            walk:
                if (past > 0)
                    past--;
                if (!(c >> 12 & 1) && !(c >> 13 & 1) && past < 0)
                    past = 0;
                cx += SDX(*dir, cy);
                cy += SDY(*dir, cy);
                if (I(int32_t, ISO_MAP_W) <= cx || I(int32_t, ISO_MAP_H) <= cy)
                    off = 1;
            }
            if (off)
                continue;
            if (pass == 1) {
                int d = *dir > 1 ? *dir - 2 : *dir + 6;
                cx += SDX(d, cy);
                cy += SDY(d, cy);
            } else if (pass == 2) {
                int d = *dir < 6 ? *dir + 2 : 6 - *dir;
                cx += SDX(d, cy);
                cy += SDY(d, cy);
            }
            if (cx < 0 || cy < 0 || I(int32_t, ISO_MAP_W) <= cx || I(int32_t, ISO_MAP_H) <= cy)
                continue;
            c = OCC(cx, cy);
            if ((c & 1) || (c >> 1 & 1) || (c >> 3 & 1) || (c >> 16 & 0xfff) || ((c >> 8 & 0xf) && !pads) ||
                (c >> 12 & 1) || spoilt)
                continue;
            *x = (cy & 1) * 0x20 + cx * 0x40 + 0x20 - I(int32_t, 0xd709);
            *y = cy * 0x10 + 0x10 - I(int32_t, 0xd71e);
            if (I(uint8_t, 0xeea) & 1)
                IsoSetTileSet(g_iso, 1, cx, cy);
            if (!pads)
                return 0;
            for (uint32_t side = 0; side < 4; side++)
                if (!(c >> 8 & (1u << side) & 0xf) && !(c >> 4 & (1u << side) & 0xf))
                    return (int32_t)side;
        }
    }
    return -1;
}
#define PL(u, off) I(int32_t, P(uint8_t, u, 0x14) * ISO_PLAYER_SIZE + (off))

/* 0x100e7b9b: unit `id` in plant +0x9a comes out of it: without the plant it dies
 * (animation 0x20) and, the first time (+0x3e bit 30), counts as a loss for its player.
 * Out of a plant of kind 0x45 or type 100-103 it first goes back to its group when the
 * plant is its player's main one (+0xd6cb; 0x100958a8), else looks for a way out over 8
 * rays; out of any other plant it goes back to its group or looks over 5 rays. The way
 * out (cell bits for pads when its kind +0x32/+0x74 is 1) becomes its goal (+0x74/+0x76),
 * it takes a spot near it and moves there, leaves the plant (both +0x9a cleared) and
 * takes state and action 0x1e; when no way is found or the move fails it tries again
 * later (+0x1a7 = 0x10). In a network game another player's unit only lets go of the
 * plant (+0x9a, +0x10e bit 31). 1 */
int32_t __cdecl unit_leave_plant(uint32_t id)
{
    void *units = IP(uint8_t **, ISO_UNITS); /* (an array of 4-byte pointers) */
    uint8_t *u = PTR32_AT(uint8_t *, units, id & 0xffff);
    if (I(int32_t, 0x175) && !unit_is_local(id)) {
        P(uint16_t, u, 0x9a) = 0;
        P(uint32_t, u, 0x10e) &= 0x7fffffff;
        return 1;
    }
    uint8_t *pl = PTR32_AT(uint8_t *, units, P(uint16_t, u, 0x9a));
    if (!pl) {
        unit_kill(id & 0xffff, 0x20, 1, 0);
        if (!(P(uint32_t, u, 0x3e) >> 30 & 1)) {
            score_unit_killed(P(uint32_t, u, 0x10), P(uint8_t, u, 0x14), P(uint8_t, u, 0x14));
            P(uint32_t, u, 0x3e) |= 0x40000000;
        }
        return 1;
    }
    int32_t dir = 0, x = P(int16_t, u, 0x52), y = P(int16_t, u, 0x54), cell, r;
    int pads = P(int32_t, PP(uint8_t *, u, 0x32), 0x74) == 1;
    if (P(uint8_t, pl, 0x147) == 0x45 || (P(int32_t, pl, 0xc) >= 100 && P(int32_t, pl, 0xc) < 0x68)) {
        if (I(uint16_t, 0xd6cb + P(uint8_t, u, 0x14) * 2) == P(uint16_t, u, 0x9a) && unit_send_back(id, 0))
            return 1;
        r = plant_exit_point(P(uint16_t, u, 0x9a), &x, &y, &dir, 8, 1, 1, pads);
    } else {
        if (unit_send_back(id, 0))
            return 1;
        r = plant_exit_point(P(uint16_t, u, 0x9a), &x, &y, &dir, 5, 1, 1, pads);
    }
    if (r == -1) {
        P(uint32_t, u, 0x1a7) = 0x10;
        return 1;
    }
    P(int16_t, u, 0x74) = (int16_t)x;
    P(int16_t, u, 0x76) = (int16_t)y;
    formation_spot(id, 3, 1, 0, &x, &y, &cell, 0, 0);
    if (!unit_move_order(id, (int16_t)x, (int16_t)y, 2, 0, 0, 1, 0, 0, 1)) {
        P(uint32_t, u, 0x1a7) = 0x10;
        return 1;
    }
    if (P(uint16_t, u, 0x9a)) {
        P(uint16_t, PTR32_AT(uint8_t *, units, P(uint16_t, u, 0x9a)), 0x9a) = 0;
        P(uint16_t, u, 0x9a) = 0;
    }
    unit_set_state(id, 0x1e);
    unit_set_action(id, 0x1e, 1, 0);
    return 1;
}

/* 0x100e80fa: unit `id`, just built, leaves its plant (+0x9a): it heads for its player's
 * rally point (+0x2db7/+0x2dbb when +0x2dbf is set) or the plant's way out (0x100e761b),
 * keeps that as its goal (+0x74/+0x76), takes a free spot near it (at a random facing; a
 * second try without the rings) and moves there; it is then no longer paired with the
 * plant (+0x10e bit 18 cleared) and takes action 0xc, or with a rally point no target and
 * action 0xf. When no way out or spot is found it tries again later (+0x1a7 = 0x10; 0 when
 * no spot). In a network game another player's unit only clears bit 18. 1 */
int32_t __cdecl unit_exit_plant(uint32_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (I(int32_t, 0x175) && !unit_is_local(id)) {
        P(uint32_t, u, 0x10e) &= 0xfffbffff;
        return 1;
    }
    int32_t dir = P(uint8_t, u, 0x79), x = P(int16_t, u, 0x52), y = P(int16_t, u, 0x54), cell, r;
    if (!PL(u, 0x2dbf)) {
        r = plant_exit_point(P(uint16_t, u, 0x9a), &x, &y, &dir, 8, 1, 1, P(int32_t, PP(uint8_t *, u, 0x32), 0x74) == 1);
    } else {
        x = PL(u, 0x2db7);
        y = PL(u, 0x2dbb);
        r = 1;
    }
    if (r == -1) {
        P(uint32_t, u, 0x1a7) = 0x10;
        return 1;
    }
    P(int16_t, u, 0x74) = (int16_t)x;
    P(int16_t, u, 0x76) = (int16_t)y;
    if (!formation_spot(id, 3, 1, (uint32_t)(crt_rand() % 8), &x, &y, &cell, 1, 1) &&
        !formation_spot(id, 3, 1, (uint32_t)(crt_rand() % 8), &x, &y, &cell, 0, 1)) {
        P(uint32_t, u, 0x1a7) = 0x10;
        return 0;
    }
    if (!unit_move_order(id, (int16_t)x, (int16_t)y, 2, 0, 0, 1, 0, 0, 1)) {
        P(uint32_t, u, 0x1a7) = 0x10;
    } else {
        if (P(int16_t, u, 0x9a)) {
            P(uint16_t, IPA(uint8_t *, ISO_UNITS, P(uint16_t, u, 0x9a)), 0x9a) = 0;
            P(uint16_t, u, 0x9a) = 0;
        }
        P(uint32_t, u, 0x10e) &= 0xfffbffff;
    }
    if (!PL(u, 0x2dbf)) {
        unit_set_action(id, 0xc, 1, 0);
    } else {
        unit_set_target(id, 0);
        unit_set_action(id, 0xf, 1, 0);
    }
    return 1;
}
