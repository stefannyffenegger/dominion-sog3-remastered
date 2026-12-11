/* The game logic, 0x100d62a0-0x100d7b3d: one step of a unit's action state machine
 * (+0x196 the state being run, +0x197 the next one). */
#include "iso_core.h"
#include "screen.h"
#include "commands.h"
#include "unitface.h"
#include "netunitmsg.h"
#include "tilepos.h"
#include "unitsettarget.h"
#include "pickat.h"
#include "netsmall.h"
#include "unitattack.h"
#include "unitaim.h"
#include "boardact.h"
#include "unitboard.h"
#include "combat.h"
#include "groups.h"
#include "netflags.h"
#include "patrol.h"
#include "pathrelease.h"
#include "playerinfo.h"
#include "sector.h"
#include "spot.h"
#include "unitstate.h"
#include "unitmove.h"
#include "unitorder.h"
#include "vecscore.h"
#include "weapons.h"
#include "vehcargo.h"
#include "netcargo.h"
#include "netboard.h"
#include "unitstand.h"
#include "unitfacing.h"
#include "unitrange.h"
#include "unitkeep.h"
#include "unitheal.h"
#include "imports.h"
#include "strfmt.h"

#define UNIT(k) (IPA(uint8_t *, ISO_UNITS, k))
#define NET I(int32_t, 0x175)
#define F(u) P(uint32_t, u, 0x10e)
#define S193(u) P(uint16_t, u, 0x193)
#define B195(u) P(uint8_t, u, 0x195)
#define CLASS(u) P(int32_t, u, 0x10)
/* a word pushed with the high half of the unit's address, as the original does */
#define HW(u, off) (((uint32_t)(uintptr_t)(u) & 0xffff0000) | P(uint16_t, u, off))
/* a field of the unit's weapon record */
#define WEAPON(u, off)                                                                       \
    P(int32_t, PP(uint8_t *, IP(uint8_t *, 0x1990), 0),                                        \
      P(int32_t, IP(uint8_t *, 0x1990), 0x2c) * P(int16_t, u, 0xe6) * 4 + (off))
#define ACT(a) unit_set_action(id, (a), 1, 0)
#define IDLE_ACT 0x1e

#define fn_100dcabd ((void(__cdecl *)(uint32_t, uint32_t))(void *)&unit_set_target)
#define fn_1006b343 ((void(__cdecl *)(uint32_t))(void *)&unit_blast)
#define fn_10071d66 ((int32_t(__cdecl *)(uint32_t, uint32_t))(void *)&cargo_walk_to)
#define fn_10071f48 ((void(__cdecl *)(uint32_t, uint32_t))(void *)&cargo_unload)
#define fn_100d9855 ((int32_t(__cdecl *)(uint32_t, uint32_t))(void *)&unit_in_range)
#define fn_100d9c57 ((int32_t(__cdecl *)(uint32_t, int32_t *))(void *)&unit_faces_target)
#define fn_100db98e ((void(__cdecl *)(uint32_t, int32_t))(void *)&unit_end_attack)
#define fn_100dbdae ((void(__cdecl *)(uint8_t *))(void *)&unit_rest_heal)
#define fn_100dc1e7 ((int32_t(__cdecl *)(uint32_t))(void *)&unit_keeps_target)
#define debug_str ((void(__cdecl *)(const char *, int32_t))imp_DebugStr)

/* no path left, not turning (+0x195 bit 2), not bit 14 of the flags */
static int finished(const uint8_t *u)
{
    return P(int16_t, u, 0x113) <= 0 && P(int16_t, u, 0x11b) <= 0 && !(P(uint8_t, u, 0x195) & 4) &&
           !(P(uint32_t, u, 0x10e) >> 14 & 1);
}

static int is_group_leader(const uint8_t *u)
{
    return P(int32_t, u, 0x10) >= 0xc && P(int32_t, u, 0x10) <= 0xf && P(uint8_t, u, 0x15) > 0;
}

/* state 0x33: boarding the carrier +0xf4 */
static void state_board(uint32_t id, uint8_t *u, uint8_t *target)
{
    if (NET && !unit_is_local(id))
        return;
    if (target || (P(int32_t, u, 0xc) >= 0x10 && P(int32_t, u, 0xc) <= 0x13)) {
        uint32_t w = P(uint16_t, u, 0xf4);
        uint8_t *c = UNIT(w);
        if (c && P(int32_t, PP(uint8_t *, u, 0x32), 0xe4) + P(uint8_t, c, 0xf3) <=
                     P(int32_t, PP(uint8_t *, c, 0x32), 0xe0)) {
            RECT r = {P(int16_t, c, 0x52) - 0x20, P(int16_t, c, 0x54) - 0x20, P(int16_t, c, 0x52) + 0x20,
                      P(int16_t, c, 0x54) + 0x20};
            POINT pt = {P(int16_t, u, 0x52), P(int16_t, u, 0x54)};
            if (rc_contains(&r, pt.x, pt.y) || (!P(uint8_t, u, 0x147) && P(int16_t, u, 0x113) <= 0 &&
                                     P(int16_t, u, 0x11b) <= 0 && !(F(u) >> 14 & 1))) {
                if (NET)
                    net_send_board(id, w, 0, 1);
                else
                    board_start(id, w, 0, 0, 1);
            }
        } else {
            if (NET)
                net_send_cargo(id, HW(u, 0xf4), 4);
            cargo_queue_remove(HW(u, 0xf4), id);
            int32_t x = P(int16_t, u, 0x52), y = P(int16_t, u, 0x54), cell = 0;
            formation_spot(id, 3, 1, 0, &x, &y, &cell, 1, 1);
            unit_move_order(id, (int16_t)x, (int16_t)y, 2, 0, 0, 1, 0, 0, 0);
            ACT(IDLE_ACT);
        }
    } else {
        if (P(uint16_t, u, 0xf4) && UNIT(P(uint16_t, u, 0xf4))) {
            if (NET && unit_is_local_u(u))
                net_send_cargo(id, HW(u, 0xf4), 4);
            cargo_queue_remove(HW(u, 0xf4), id);
        }
        ACT(IDLE_ACT);
    }
}

/* state 0x14: ready to fire at the target */
static void state_aim(uint32_t id, uint8_t *u, uint8_t *target, uint32_t tid)
{
    if (P(uint32_t, u, 0x3e) >> 23 & 1) {
        if (NET) {
            net_send_c4e(id);
        } else {
            fn_1006b343(id);
            unit_kill(id & 0xffff, 0x20, 1, 0);
            if (!(P(uint32_t, u, 0x3e) >> 30 & 1)) {
                score_unit_killed(CLASS(u), P(uint8_t, u, 0x14), P(uint8_t, u, 0x14));
                P(uint32_t, u, 0x3e) |= 0x40000000;
            }
        }
        return;
    }
    S193(u) &= 0xffef;
    B195(u) &= 0xf9;
    P(uint8_t, u, 0x177) = 0xff;
    P(int16_t, u, 0x70) = P(int16_t, u, 0x52);
    P(int16_t, u, 0x72) = P(int16_t, u, 0x54);
    if (target) {
        if (NET && (!unit_is_local(id) || P(int32_t, u, 0x149) || P(int32_t, u, 0x199)))
            return;
        if (P(int16_t, u, 0x113) > 0)
            return;
        if (!(F(u) >> 23 & 1) && !(F(u) >> 17 & 1) && !(F(u) >> 3 & 1) && P(uint8_t, u, 0x148) != 7)
            unit_order(id, 0x49, 1, 0);
        if (WEAPON(u, 0x1c) > (int32_t)P(uint16_t, u, 0xdc))
            P(uint8_t, u, 0xed) = 0;
        int32_t tmp;
        int32_t in_range = fn_100d9855(id, HW(u, 0x17d));
        int32_t facing = fn_100d9c57(id, &tmp);
        if (P(uint8_t, u, 0xed) && facing && in_range && P(uint8_t, u, 0x148) != 7) {
            unit_set_action(id, 0x18, net_delay(), 0);
            if (NET && unit_is_local(id))
                net_send_fire(id, HW(u, 0x17d), HW(u, 0x183), HW(u, 0x185), 0);
        } else if (!in_range || !facing) {
            if (F(u) >> 23 & 1)
                unit_order(id, 0x4a, 1, 0);
            ACT(0xb);
        } else if (P(int32_t, PP(uint8_t *, u, 0x32), 0x28) <= (int32_t)P(uint16_t, u, 0xdc)) {
            P(uint8_t, u, 0xed) = 1;
            P(uint8_t, u, 0xee) = 0;
        }
    } else {
        fn_100db98e(id, 1);
    }
    if (is_group_leader(u))
        group_attack(u, tid);
}

/* state 0x18: firing */
static void state_fire(uint32_t id, uint8_t *u, uint8_t *target, uint32_t tid, int32_t can)
{
    if (P(int32_t, u, 0x149) || P(int32_t, u, 0x199))
        return;
    int32_t tmp, shoot = 0;
    if (target) {
        if (NET && !unit_is_local_u(u))
            shoot = 1;
        else
            shoot = can && fn_100d9855(id, tid) && fn_100d9c57(id, &tmp);
    }
    if (shoot) {
        if (P(uint8_t, u, 0xee)) {
            S193(u) &= 0xffef;
            P(uint8_t, u, 0xee)--;
            return;
        }
        if (F(u) >> 23 & 1)
            unit_order(id, 0x1b, 1, 0);
        else if (F(u) >> 17 & 1)
            unit_order(id, 0x1c, 1, 0);
        else if (F(u) >> 3 & 1)
            unit_order(id, 0x1d, 1, 0);
        else
            ACT(0x14);
        unit_random_point(id, HW(u, 0x17d), &P(int16_t, u, 0x183), &P(int16_t, u, 0x185));
        weapon_fire_at_unit(g_iso, id & 0xffff, P(uint16_t, u, 0x17d), P(int16_t, u, 0x183), P(int16_t, u, 0x185));
        uint8_t *o = UNIT(tid);
        if (!UNIT(P(uint16_t, o, 0x18b)))
            P(uint16_t, o, 0x18b) = (uint16_t)id;
        P(uint8_t, u, 0xee) = (uint8_t)WEAPON(u, 0x20);
    } else {
        P(uint8_t, u, 0xed) = 0;
        ACT(0x14);
    }
    if (WEAPON(u, 0x1c) > (int32_t)P(uint16_t, u, 0xdc))
        ACT(0x14);
    if (is_group_leader(u) && (!NET || unit_is_local_u(u)))
        group_attack(u, tid);
}

/* the common part of state 0x1f: following a unit, or going back to the guard point */
void unit_guard_step(uint32_t id, uint8_t *u)
{
    if (S193(u) >> 3 & 1) {
        int32_t r = WEAPON(u, 4) / 2;
        if (r <= 0xe1)
            r = 0xe1;
        if (!unit_near(id, r, P(int16_t, u, 0x187), P(int16_t, u, 0x189), 1) && !(B195(u) & 2)) {
            int32_t x = P(int16_t, u, 0x187), y = P(int16_t, u, 0x189), cell = 0;
            formation_spot(id, 3, 1, 0, &x, &y, &cell, 0, 0);
            if (!patrol_order(id, (uint32_t)-1, 1, 1, 0, 0, 0, 1)) {
                int32_t on = P(int16_t, u, 0x113) > 0;
                path_release(id, on ? P(int16_t, u, 0x11b) : -1, 1, on);
            }
            if (unit_move_order(id, (int16_t)x, (int16_t)y, 3, 0, 0, 1, 0, 0, 0) > 0)
                B195(u) |= 2;
        } else if (P(int16_t, u, 0x113) <= 0 && P(int16_t, u, 0x11b) <= 0 && !(F(u) >> 14 & 1)) {
            B195(u) &= 0xf9;
        }
    } else {
        uint8_t *o = UNIT(P(uint16_t, u, 0x1ab));
        if (o) {
            S193(o) |= 2;
            if (!unit_within(id, HW(u, 0x1ab), 1) && !(B195(u) & 2)) {
                int32_t x = P(int16_t, o, 0x52), y = P(int16_t, o, 0x54), cell = 0, dir = 0;
                if (!(S193(u) >> 6 & 1)) {
                    int moving = P(uint8_t, o, 0x196) == 0x17 || P(uint8_t, o, 0x196) == 0xf;
                    x = moving ? P(int16_t, o, 0x52) : P(int16_t, o, 0x70);
                    y = moving ? P(int16_t, o, 0x54) : P(int16_t, o, 0x72);
                }
                unit_faces_unit(id, HW(u, 0x1ab), &dir);
                dir = G(int32_t, 0x10157350 + dir * 4);
                formation_spot(id, 3, 1, dir, &x, &y, &cell, 1, 0);
                if (unit_move_order(id, (int16_t)x, (int16_t)y, 1, 0, 0, 1, 0, 0, 0) > 0)
                    B195(u) |= 2;
            } else if (P(int16_t, u, 0x113) <= 0 && P(int16_t, u, 0x11b) <= 0 && !(F(u) >> 14 & 1)) {
                B195(u) &= 0xf9;
            }
        } else {
            P(uint16_t, u, 0x1ab) = 0;
            S193(u) &= 0xfffb;
            ACT(IDLE_ACT);
        }
    }
}

/* state 0x1f of this state machine */
static void state_guard(uint32_t id, uint8_t *u)
{
    if (P(uint8_t, u, 0x10e) & 1)
        fn_100db98e(id, 1);
    unit_guard_step(id, u);
    fn_100dbdae(u);
}

/* 0x100d62a0: one step of unit `id`'s state machine. A delay (+0x199) holds it until that
 * tick. Leaving the idle state 0x1e calls the handler of its type. */
void __cdecl unit_ai_state(uint32_t id)
{
    uint8_t *u = UNIT(id & 0xffff);
    if (!u)
        return;
    if (P(uint32_t, u, 0x199)) {
        if (I(uint32_t, 0x17dd) < P(uint32_t, u, 0x199)) {
            if (NET && unit_is_local_u(u) && P(uint8_t, u, 0x197) == 0xb && (S193(u) >> 11 & 1) &&
                P(uint32_t, u, 0x199) - (uint32_t)net_delay() <= I(uint32_t, 0x17dd)) {
                fn_100dcabd(id, HW(u, 0x17f));
                net_send_attack(id, HW(u, 0x17f), 0);
                S193(u) &= 0xf7ff;
            }
            return;
        }
        P(uint32_t, u, 0x199) = 0;
        /* (ours) an attack still waiting to be sent goes now: with a network delay of one
         * tick the step after the order already falls on its tick, and the original then
         * dropped the attack (the unit went idle without a target) */
        if (NET && unit_is_local_u(u) && P(uint8_t, u, 0x197) == 0xb && (S193(u) >> 11 & 1)) {
            fn_100dcabd(id, HW(u, 0x17f));
            net_send_attack(id, HW(u, 0x17f), 0);
            S193(u) &= 0xf7ff;
        }
    }
    uint32_t tid = P(uint16_t, u, 0x17d);
    uint8_t *target = UNIT(tid);
    int32_t can = unit_can_attack(id, tid, 0, 1);
    uint32_t prev = P(uint8_t, u, 0x196);
    P(uint8_t, u, 0x196) = P(uint8_t, u, 0x197);
    uint8_t state = P(uint8_t, u, 0x196);
    if (prev == 0x1e && state != 0x1e && (CLASS(u) < 0x40 || CLASS(u) > 0x9f)) {
        int32_t k = P(int32_t, PP(uint8_t *, u, 0x32), 4);
        if (k >= 0 && G(uint32_t, 0x10118d90 + k * 12))
            ((void(__cdecl *)(uint8_t *))(uintptr_t)G(uint32_t, 0x10118d90 + k * 12))(u);
    }
    switch (state) {
    case 0xa:
    case 0xf:
    case 0x17:
        if (finished(u))
            ACT(IDLE_ACT);
        break;
    case 0xb: {
        int32_t ready = fn_100dc1e7(id);
        if (target && can && ready) {
            if (S193(u) >> 5 & 1)
                unit_engage(id, tid);
            else
                unit_attack_move(id, tid);
        } else {
            fn_100db98e(id, 1);
        }
        break;
    }
    case 0xc:
        if (finished(u)) {
            if (target) {
                ACT(0xb);
                if (NET && unit_is_local(id))
                    net_send_attack(id, HW(u, 0x17d), 0);
            } else {
                ACT(IDLE_ACT);
            }
        }
        break;
    case 0xd:
        unit_send_to_meeting(id, 0, 0, 1);
        ACT(0xf);
        break;
    case 0x10:
        if (finished(u)) {
            S193(u) &= 0xff7f;
            uint16_t w = refinery_at(P(int16_t, u, 0x52), P(int16_t, u, 0x54), P(uint8_t, u, 0x14), 1);
            if (w) {
                P(uint16_t, u, 0x17d) = w;
                if (!P(uint16_t, UNIT(w), 0x9a)) {
                    P(uint16_t, UNIT(w), 0x9a) = (uint16_t)id;
                    ACT(0x13);
                }
            } else {
                P(uint32_t, u, 0x3e) &= 0xfdffffff;
                ACT(IDLE_ACT);
            }
        }
        break;
    case 0x12:
        if (target)
            unit_go_into_plant(id, tid);
        else
            ACT(IDLE_ACT);
        break;
    case 0x13:
        if (target)
            unit_reach_plant(id, tid);
        else
            ACT(IDLE_ACT);
        break;
    case 0x14:
        state_aim(id, u, target, tid);
        break;
    case 0x18:
        state_fire(id, u, target, tid, can);
        break;
    case 0x1e:
        if (P(uint8_t, u, 0x10e) & 1)
            fn_100db98e(id, 1);
        break;
    case 0x1f:
        state_guard(id, u);
        break;
    case 0x32:
        if ((target || (P(int32_t, u, 0xc) >= 0x10 && P(int32_t, u, 0xc) <= 0x13)) &&
            fn_10071d66(HW(u, 0xf4), id)) {
            ACT(0x33);
        } else {
            if (NET && unit_is_local_u(u))
                net_send_cargo(id, HW(u, 0xf4), 4);
            cargo_queue_remove(HW(u, 0xf4), id);
            ACT(IDLE_ACT);
        }
        break;
    case 0x33:
        state_board(id, u, target);
        break;
    case 0x34:
        fn_10071f48(HW(u, 0xf4), id);
        ACT(IDLE_ACT);
        break;
    case 0x41:
        if (target && P(int32_t, PP(uint8_t *, u, 0x32), 0x78))
            board_approach(id, tid);
        break;
    case 0x42:
        if (target && P(int32_t, PP(uint8_t *, u, 0x32), 0x78) && (!NET || unit_is_local(id)))
            board_arrive(id, tid);
        break;
    case 0x43:
        if (target && P(int32_t, PP(uint8_t *, u, 0x32), 0x78) && (!NET || unit_is_local(id))) {
            uint8_t *o = UNIT(tid);
            if (o && P(uint8_t, o, 0x14) == P(uint8_t, u, 0x14) && !(P(uint32_t, o, 0x3e) >> 12 & 1) &&
                P(int16_t, o, 0xd6) == (int16_t)unit_max_health(o, 0))
                ACT(IDLE_ACT);
            else if (NET)
                net_send_board(id, tid, 1, 0);
            else
                board_start(id, tid, 1, 0, 0);
        }
        break;
    case 0xe:
    case 0x15:
    case 0x16:
    case 0x19:
    case 0x1a:
    case 0x21:
    case 0x22:
    case 0x23:
    case 0x28:
    case 0x29:
        break;
    default:
        debug_str((const char *)ORIG_PTR(0x1015925c), state);
        ACT(IDLE_ACT);
        break;
    }
}

/* 0x100bb729: unit `id` heads into plant `plant` (only a local unit in a network game):
 * when the plant is free or already its, not its player's main plant (unless +0x3e bit
 * 27), powered (+0x42), and not a repair plant (bit 26) for kinds 0-7 and 0xc-0x17 other
 * than 0x10-0x13: it moves to the plant's cell (a local unit; otherwise as if moved), takes
 * the plant (+0x9a, +0x195 bit 1) and action 0x13. When it may not, it drops its target and
 * takes action 0x1e: 0. Otherwise 1. Not reached by a test. */
int32_t __cdecl unit_go_into_plant(uint32_t id, uint16_t plant)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff), *pl = IPA(uint8_t *, ISO_UNITS, plant);
    if (I(int32_t, 0x175) && !unit_is_local(id))
        return 1;
    if (P(uint16_t, pl, 0x9a) && P(uint16_t, pl, 0x9a) != (id & 0xffff))
        return 1;
    int32_t t = P(int32_t, u, 0xc);
    if ((I(uint16_t, 0xd6cb + P(uint8_t, u, 0x14) * 2) == plant && !(P(uint32_t, pl, 0x3e) >> 27 & 1)) || !P(int16_t, pl, 0x42) ||
        (((t >= 0 && t < 8) || (t > 0xb && t < 0x18)) && (t < 0x10 || t > 0x13) && (P(uint32_t, pl, 0x3e) >> 26 & 1))) {
        unit_set_target((uint16_t)id, 0);
        unit_set_action(id, 0x1e, 1, 0);
        return 0;
    }
    int x = P(int16_t, pl, 0x52), sx, sy;
    uint32_t y = (uint32_t)(int32_t)P(int16_t, pl, 0x54);
    IsoSnapTilePosC(g_iso, &x, &y, &sx, &sy);
    int32_t r = (!I(int32_t, 0x175) || unit_is_local(id)) ? unit_move_order(id, (int16_t)sx, (int16_t)sy, 2, 0, 0, 1, 0, 0, 1) : 1;
    if (r > 0) {
        P(uint16_t, pl, 0x9a) = (uint16_t)id;
        P(uint8_t, u, 0x195) |= 2;
    }
    unit_set_action(id, 0x13, 1, 0);
    return 1;
}

/* 0x100bbaa3: unit `id` at plant `plant`: a plant that is not its player's +0xd6f9 one,
 * nor a pad or repair plant (+0x3e bits 27, 26), or one without power (+0x42), sends it
 * away (no target, the plant's +0x9a cleared, action 0x1e): 0. Otherwise, when the plant is
 * free or its and the unit is not busy (+0x113, +0x119 below 1): a unit without a state
 * inside the plant's box goes in (+0x195 bit 1 off; unless +0x195 bit 0: facing 0 it is
 * hidden inside, +0x9a the plant, order 0x27, sent in a network game; another facing turns
 * it first) and one outside it is sent away; a kind 0-0xf in state '"' gets command 0. 1.
 * Not reached by a test. */
int32_t __cdecl unit_reach_plant(uint32_t id, uint32_t plant)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff), *pl = IPA(uint8_t *, ISO_UNITS, plant & 0xffff);
    if (!u || !pl)
        return 0;
    if ((!I(int16_t, 0xd6f9 + P(uint8_t, u, 0x14) * 2) && !(P(uint32_t, pl, 0x3e) >> 27 & 1) && !(P(uint32_t, pl, 0x3e) >> 26 & 1)) ||
        !P(int16_t, pl, 0x42)) {
        unit_set_target((uint16_t)id, 0);
        P(uint16_t, pl, 0x9a) = 0;
        unit_set_action(id, 0x1e, 1, 0);
        return 0;
    }
    if ((P(uint16_t, pl, 0x9a) && P(uint16_t, pl, 0x9a) != (id & 0xffff)) || P(int16_t, u, 0x113) >= 1 || P(int16_t, u, 0x119) >= 1)
        return 1;
    if (P(uint8_t, u, 0x147)) {
        if (P(int32_t, u, 0x10) >= 0 && P(int32_t, u, 0x10) < 0x10 && P(uint8_t, u, 0x147) == '"')
            unit_command(id, 0, 0);
        return 1;
    }
    if (!(P(uint32_t, pl, 0x3e) >> 6 & 1))
        unit_update_bounds(plant);
    else
        SpriteGetBounds(IP(void *, ISO_HSL), PP(void *, pl, 4), (RECT *)(pl + 0xc6));
    int16_t x = P(int16_t, u, 0x52), y = P(int16_t, u, 0x54);
    if (x < P(int32_t, pl, 0xc6) || P(int32_t, pl, 0xce) <= x || y < P(int32_t, pl, 0xca) || P(int32_t, pl, 0xd2) <= y) {
        P(uint16_t, pl, 0x9a) = 0;
        unit_set_action(id, 0x1e, 1, 0);
        return 1;
    }
    P(uint8_t, u, 0x195) &= 0xfd;
    if (P(uint8_t, u, 0x195) & 1)
        return 1;
    P(int16_t, u, 0x70) = x;
    P(int16_t, u, 0x72) = y;
    P(int16_t, u, 0x18b) = 0;
    if (!P(uint8_t, u, 0x79)) {
        P(uint8_t, u, 0x79) = 0;
        P(uint8_t, u, 0x7b) = 0;
        P(uint8_t, u, 0x7a) = 0;
        P(uint8_t, u, 0x7d) = 1;
        P(uint32_t, u, 0x10e) |= 0x80000000;
        P(uint16_t, u, 0x9a) = (uint16_t)plant;
        unit_set_action(id, 0x1e, 1, 0);
        unit_order(id, 0x27, 1, 0);
        if (I(int32_t, 0x175))
            net_send_order(id, 0x27, 0, 0);
    } else {
        unit_face(id, 0, 1, 0);
    }
    return 1;
}
