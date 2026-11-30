/* The game logic, 0x100616d4 on: the computer player's task handlers (reached through the
 * table in aitasks.c) and the tasks they start. Tasks are 0x74 bytes (0x1018b600): +8 the
 * player, +0x20 active, +0x2c the step, +0x30 the type. Not reached by a test. */
#include "iso_core.h"
#include "selhandlers.h"
#include "aitasks.h"
#include "debugtime.h"
#include "playerinfo.h"
#include "unitinfo.h"
#include "squadmerge.h"
#include "squadorders.h"
#include "squadpick.h"
#include "aibuild.h"
#include "squadlist.h"
#include "aibase.h"
#include "aisquads.h"
#include "squadtarget.h"
#include "aigroup.h"
#include "combat.h"
#include "targets.h"
#include "unitorder.h"
#include "orders.h"
#include "vehcargo.h"
#include "squaddefend.h"
#include "structrepair.h"
#include "structcmd.h"
#include "aiconds.h"
#include "buildtick.h"
#include "netupgrade.h"
#include "aihandlers.h"

#define TASK(i, off) P(int32_t, G(uint8_t *, 0x1018b600), (i) * 0x74 + (off))
#define SQUAD(i, off) P(int32_t, G(uint8_t *, 0x1018b608), (i) * 0x130 + (off))
#define TARGET(i, off) P(int32_t, G(uint8_t *, 0x1018b610), (i) * 0x120 + (off))
#define AIP(p, type, off) P(type, G(uint8_t *, 0x1018b604), (p) * 0x143 + (off))
#define crt_abs ORIG(int32_t(__cdecl *)(int32_t), 0x100f4f80)
#define ai_list_first ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x100e2ee5)
#define ECON(row, off) P(uint32_t, P(uint8_t *, I(uint8_t *, 0x18ec), 0), (off) + P(int32_t, I(uint8_t *, 0x18ec), 0x2c) * (row) * 4)

/* 0x100616d4: the player's upgrade task (type 0xd) for `target`, a new one (in list 7,
 * active, step 3, with `a`) when there is none. The task, or -1 */
int32_t __cdecl task_new_upgrade(int32_t player, int32_t target, int32_t a, int32_t steps)
{
    int32_t t = ai_list_first(player, 7);
    while (t != -1 && (TASK(t, 0x30) != 0xd || TASK(t, 0x4c) != target))
        t = task_next(t);
    if (t == -1 && (t = task_new(player, 0xd, 7, steps)) != -1) {
        TASK(t, 0x20) = 1;
        TASK(t, 0x4c) = target;
        TASK(t, 0x50) = a;
        TASK(t, 0x2c) = 3;
    }
    return t;
}

/* 0x100617f9: the upgrade task's step: a target that is gone ends the task. Otherwise,
 * when the player upgrades (+0xda), may rebuild that kind (`can_rebuild`), the unit is not
 * kept from it (`unit_repair_blocked`), and the AI can afford things: with more men and
 * material than the upgrade's costs (+0x18ec +0x28/+0x2c) the unit is upgraded
 * (0x1009fe2b) and the task ends (1), else with +0x50 set the AI marks a build as done. */
int32_t __cdecl task_upgrade(int32_t t)
{
    ai_timing_start();
    int32_t player = TASK(t, 8), target = TASK(t, 0x4c), a = TASK(t, 0x50);
    uint32_t side = AIP(player, uint8_t, 0xd);
    int32_t kind = TARGET(target, 0x24);
    uint32_t unit = target == -1 ? 0 : (uint32_t)TARGET(target, 0x20);
    if (!unit || target < 0 || target > 1999) {
        task_finish(t);
        return 0;
    }
    uint32_t men_cost = ECON(kind * 4 + (int32_t)side, 0x28), mat_cost = ECON(kind * 4 + (int32_t)side, 0x2c);
    uint32_t mat = I(uint32_t, player * ISO_PLAYER_SIZE + 0x1b9b), men = I(uint32_t, player * ISO_PLAYER_SIZE + 0x1b97);
    int32_t done = 0;
    if (AIP(player, int16_t, 0xda) && can_rebuild((uint8_t)player, kind, side) && !unit_repair_blocked((uint16_t)unit) &&
        ai_can_afford(player)) {
        if (men_cost < men && mat_cost < mat) {
            ai_upgrade_unit(unit);
            task_finish(t);
            done = 1;
        } else if (a != -1) {
            ai_build_done(player);
        }
    }
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fa84), 0);
    return done;
}

/* 0x10061ae1: the player's attack task (type 7) for squad `squad`, a new one (list 7,
 * active; the squad and its partner +0xdc keep it in +0x1c) when there is none. The new
 * task, or -1 when one exists or none could be made */
int32_t __cdecl task_new_defend(int32_t player, int32_t squad, int32_t steps)
{
    for (int32_t t = ai_list_first(player, 7); t != -1; t = task_next(t))
        if (TASK(t, 0x30) == 7 && TASK(t, 0x38) == squad)
            return -1;
    int32_t n = task_new(player, 7, 7, steps);
    if (n != -1) {
        TASK(n, 0x20) = 1;
        TASK(n, 0x38) = squad;
        SQUAD(squad, 0x1c) = n;
        if (SQUAD(squad, 0xdc) != -1)
            SQUAD(SQUAD(squad, 0xdc), 0x1c) = n;
    }
    return n;
}

/* 0x10061a7e: an attack task for each of the player's squads (list 3); the last result */
int32_t __cdecl squads_new_defend(int32_t player, int32_t steps)
{
    int32_t r = -1;
    for (int32_t s = ai_list_first(player, 3); s != -1; s = squad_next(s))
        r = task_new_defend(player, s, steps);
    return r;
}

/* 0x10061c34: the attack stops: no target for the task (+0x40, +0x44) or its squad
 * (+0x30), 0x100932d4, step 5 */
void __cdecl defend_lost(int32_t t, int32_t squad, int32_t a3)
{
    TASK(t, 0x40) = -1;
    SQUAD(squad, 0x30) = -1;
    TASK(t, 0x44) = -1;
    squad_return_to_base(squad, a3, 0);
    TASK(t, 0x2c) = 5;
}

/* 0x10061cc3: the attack on `target` starts: the task and squad keep it, a target for the
 * squad is picked (`target_pick`), a squad of a side 0 or 3 player merges its +0x131 squad
 * in, the squad gets ready and moves (priority 10); with +0x6a above 0, 0x1009350e; the
 * squad attacks, 0x10092dfc runs, step 6 */
void __cdecl defend_engage(int32_t t, int32_t squad, int32_t target)
{
    int32_t player = TASK(t, 8), a = TASK(t, 0x38);
    int8_t side = AIP(player, int8_t, 0xd);
    TASK(t, 0x40) = target;
    SQUAD(squad, 0x30) = target;
    TASK(t, 0x44) = target_pick(target, 0, squad);
    if (side == 3 || side == 0)
        squad_merge(squad, AIP(player, int32_t, 0x131), 0);
    squad_ready(squad);
    squad_arrived(squad, 10);
    if (AIP(player, int32_t, 0x6a) > 0)
        base_call_help(a, squad, target);
    squad_attack_target(squad, TASK(t, 0x44));
    squad_repair_mode(a, 1);
    TASK(t, 0x2c) = 6;
}

/* 0x10061e7e: the squad regroups: with members (+0x34) and no target (+0x44), 0x100932d4;
 * no target, step 2 */
void __cdecl defend_cleared(int32_t t, int32_t squad, int32_t a3)
{
    if (P(int16_t, G(uint8_t *, 0x1018b608), a3 * 0x130 + 0x34) && TASK(t, 0x44) == -1)
        squad_return_to_base(squad, a3, 0);
    TASK(t, 0x44) = -1;
    TASK(t, 0x2c) = 2;
}

/* 0x10061f17: the attack task's step ("Defend Base"). A pending target +0x48 joins the
 * partner squad (+0xdc, else the player's +0x135); without a live target +0x44 the squad
 * is sent to the base (`ai_send_to_base`, counter +0x64), else that unit attacks it.
 * Step 1 makes the partner squad (`squad_new`, kind 2, list 7) and waits (step 2). Step 2
 * looks for a threat at the base (`base_threat`): one starts the attack, otherwise the
 * squad gathers and every 50th wait merges the partner back. Step 6: with neither threat
 * left (+0xe0, +0xe8) it regroups (1), a dead partner squad stops (step 1, 1), else
 * it keeps or picks a target (1). Step 5 waits for the partner to fill up (+0x128 below
 * its size: `ai_squad_review`) or merges it back (step 1) unless a threat starts the
 * attack. Every step logs its time. */
int32_t __cdecl task_defend(int32_t t)
{
    uint32_t start = timeGetTime();
    int32_t player = TASK(t, 8), squad = TASK(t, 0x38), partner = SQUAD(squad, 0xdc);
    int32_t home = AIP(player, int16_t, 0x135), step = TASK(t, 0x2c), target = TASK(t, 0x44), pending = TASK(t, 0x48);
    if (pending != -1 && TARGET(pending, 0x20)) {
        squad_add_unit(partner == -1 ? home : partner, pending);
        if (target == -1 || !TARGET(target, 0x20)) {
            uint32_t n = (uint32_t)TASK(t, 100)++;
            ai_send_to_base(pending, squad, n, 1, 1);
        } else {
            ai_unit_attack((uint32_t)TARGET(pending, 0x20), (uint32_t)TARGET(target, 0x20));
            if (partner != -1)
                squad_arrived(partner, 10);
        }
        TASK(t, 0x48) = -1;
    }
    if (step == 1) {
        TASK(t, 0x68) = 0;
        if (partner == -1) {
            partner = squad_new(player, 2, 7, 0);
            SQUAD(squad, 0xdc) = partner;
            SQUAD(squad, 0x1c) = t;
            SQUAD(partner, 0x1c) = t;
        }
        TASK(t, 0x2c) = 2;
        TASK(t, 0x58) = 1;
        ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fad8), start);
    }
    if (step == 2) {
        TASK(t, 0x58)++;
        int32_t threat = base_threat(squad);
        if (threat == -1) {
            squad_repair_mode(squad, 0);
            if (TASK(t, 0x58) % 0x32 == 0) {
                squad_merge(home, partner, 0);
                TASK(t, 0x58) = 0;
            }
        } else {
            defend_engage(t, partner, threat);
        }
        ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013faf8), start);
    }
    if (step == 6) {
        TASK(t, 0x68)++;
        base_threat(squad);
        if (!SQUAD(squad, 0xe0) && !SQUAD(squad, 0xe8)) {
            defend_cleared(t, partner, squad);
            ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fb4c), start);
            return 1;
        }
        squad_repair_mode(squad, 0);
        if (!P(int16_t, G(uint8_t *, 0x1018b608), partner * 0x130 + 0x34)) {
            defend_lost(t, partner, squad);
            TASK(t, 0x2c) = 1;
            ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fb6c), start);
            return 1;
        }
        if (TASK(t, 0x44) == -1) {
            if (TASK(t, 0x40) == -1) {
                defend_cleared(t, partner, squad);
            } else {
                int32_t pick = target_pick(TASK(t, 0x40), 0, partner);
                TASK(t, 0x44) = pick;
                if (squad_arrived(partner, 10))
                    squad_ready(partner);
                squad_attack_target(partner, pick);
                TASK(t, 0x2c) = 6;
            }
        } else {
            squad_attack_on(partner, target);
        }
        ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fbe0), start);
        return 1;
    }
    if (step == 5) {
        int32_t threat = base_threat(squad);
        if (threat == -1) {
            if ((uint32_t)SQUAD(partner, 0x128) < P(uint16_t, G(uint8_t *, 0x1018b608), partner * 0x130 + 0x34)) {
                ai_squad_review(partner);
            } else {
                TASK(t, 0x2c) = 1;
                squad_merge(home, partner, 0);
            }
        } else {
            defend_engage(t, partner, threat);
        }
        ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fbfc), start);
    }
    return 0;
}

/* 0x10062b12: the player's "Reserves rush" task (type 0xf) at unit type `type`: an existing
 * one is turned to that type (targets cleared, step 1) unless it already has it; else a new
 * one (list 7, active, step 1). The task, or -1 */
int32_t __cdecl task_new_rush(int32_t player, int32_t type, int32_t steps)
{
    int32_t t = ai_list_first(player, 7);
    while (t != -1 && TASK(t, 0x30) != 0xf)
        t = task_next(t);
    if (t == -1) {
        t = task_new(player, 0xf, 7, steps);
        if (t != -1) {
            TASK(t, 0x50) = type;
            TASK(t, 0x40) = -1;
            TASK(t, 0x44) = -1;
            TASK(t, 0x2c) = 1;
            TASK(t, 0x20) = 1;
        }
        return t;
    }
    if (TASK(t, 0x50) != type) {
        TASK(t, 0x50) = type;
        TASK(t, 0x40) = -1;
        TASK(t, 0x44) = -1;
        TASK(t, 0x2c) = 1;
    }
    return t;
}

/* 0x10062d10: the "Reserves rush" step. A pending unit (+0x48) makes the reserve squad
 * (+0x135) attack and join the rush squad (+0x38). Step 1 finds a target of the type
 * (`squad_pick_with`), makes the rush squad (kind 2, list 2) and takes in the reserves;
 * with no target the squad goes back to the reserves, they retreat and the task ends.
 * Otherwise it attacks (step 6). Step 6: a dead rush squad goes back and ends the task;
 * without a target it picks one again or goes back to step 1; else the reserves join and
 * it attacks on. 1 when engaged */
int32_t __cdecl task_rush(int32_t t)
{
    uint32_t start = timeGetTime();
    uint32_t player = (uint32_t)TASK(t, 8);
    int32_t home = AIP(player, int16_t, 0x135), type = TASK(t, 0x50), target = TASK(t, 0x40), step = TASK(t, 0x2c);
    int32_t pick = TASK(t, 0x44), squad = TASK(t, 0x38);
#define MEMBERS(s) P(int16_t, G(uint8_t *, 0x1018b608), (s) * 0x130 + 0x34)
    if (TASK(t, 0x48) != -1 && squad != -1 && pick != -1) {
        squad_attack_on(home, pick);
        squad_merge(squad, home, 0);
        TASK(t, 0x48) = -1;
    }
    if (step == 1) {
        if (target == -1)
            TASK(t, 0x40) = target = squad_pick_with(player, (uint32_t)type);
        if (target == -1 && squad == -1)
            return 0;
        if (squad == -1) {
            TASK(t, 0x38) = squad = squad_new((int32_t)player, 2, 2, 0);
            SQUAD(squad, 0x1c) = t;
        }
        if (MEMBERS(home)) {
            squad_merge(squad, home, 0);
            TASK(t, 0x2c) = 6;
        }
        if (target == -1) {
            squad_merge(home, squad, 1);
            squad_retreat(home);
            task_finish(t);
            ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fd70), start);
            return 0;
        }
        if (pick == -1) {
            pick = target_pick(target, type, squad);
            squad_attack_target(squad, pick);
        }
        TASK(t, 0x2c) = 6;
    }
    if (step == 6) {
        TASK(t, 0x68)++;
        if (!MEMBERS(squad)) {
            squad_merge(home, squad, 1);
            squad_retreat(home);
            task_finish(t);
            return 0;
        }
        if (TASK(t, 0x44) == -1) {
            if (target != -1) {
                int32_t p = target_pick(target, type, squad);
                TASK(t, 0x44) = p;
                squad_merge(squad, home, 0);
                squad_attack_target(squad, p);
                ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fde0), start);
                return 0;
            }
            TASK(t, 0x2c) = 1;
        } else {
            if (MEMBERS(home))
                squad_merge(squad, home, 0);
            if (pick != -1)
                squad_attack_on(squad, pick);
        }
    }
#undef MEMBERS
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fe08), start);
    return 1;
}

/* 0x100631c5: the player's "Rush" task (type 0x10), a new one (list 7, active) when there
 * is none */
int32_t __cdecl task_new_strike(int32_t player, int32_t steps)
{
    for (int32_t t = ai_list_first(player, 7); t != -1; t = task_next(t))
        if (TASK(t, 0x30) == 0x10)
            return t;
    int32_t n = task_new(player, 0x10, 7, steps);
    if (n != -1)
        TASK(n, 0x20) = 1;
    return n;
}

/* 0x10063294: the "Rush" step: all the player's squads strike one threat. While attacking
 * (step 6), a pending unit (+0x48) attacks the target. Step 1 makes the strike squad
 * (kind 2, list 2) with the reserves, finds a threat (`squad_pick_with` of the task's
 * type, else `squad_pick_attack`) and its target; without a target the squad retreats
 * into the reserves and the task ends. Every other squad of kinds 1, 2 or 6 in list 2 is
 * merged in, its task ended and it idles (a kind 3 or other squad is merged in but kept);
 * then it attacks (step 6). Step 6 ends the task when the threat, target or squad is gone
 * (the squad back into the reserves), else attacks on. */
int32_t __cdecl task_strike(int32_t t)
{
    uint32_t start = timeGetTime();
    uint32_t player = (uint32_t)TASK(t, 8);
    int32_t type = TASK(t, 0x50), threat = TASK(t, 0x40), target = TASK(t, 0x44), squad = TASK(t, 0x38);
    int32_t home = AIP(player, int16_t, 0x135), step = TASK(t, 0x2c), unit = TASK(t, 0x48);
#define MEMBERS(s) P(int16_t, G(uint8_t *, 0x1018b608), (s) * 0x130 + 0x34)
    if (unit != -1 && TARGET(unit, 0x20) && step == 6 && target != -1 && TARGET(target, 0x20))
        ai_unit_attack((uint32_t)TARGET(unit, 0x20), (uint32_t)TARGET(target, 0x20));
    if (TASK(t, 0x2c) == 1) {
        if (squad == -1) {
            TASK(t, 0x38) = squad = squad_new((int32_t)player, 2, 2, 0);
            SQUAD(squad, 0x1c) = t;
            squad_merge(squad, home, 0);
        }
        threat = squad_pick_with(player, (uint32_t)type);
        if (threat == -1)
            threat = squad_pick_attack(player, 1, 1);
        if (threat == -1) {
            ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fe44), start);
            return 0;
        }
        TASK(t, 0x40) = threat;
        SQUAD(threat, 0x1c) = t;
        target = SQUAD(threat, 0x2c) == -1 ? target_pick(threat, type, TASK(t, 0x38)) : SQUAD(threat, 0x2c);
        if (target == -1) {
            squad_retreat(squad);
            squad_merge(home, squad, 1);
            task_finish(t);
            ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fe60), start);
            return 0;
        }
        TASK(t, 0x40) = threat;
        TASK(t, 0x44) = target;
        int32_t next = ai_list_first((int32_t)player, 2);
        TASK(t, 0x38) = squad;
        SQUAD(squad, 0x30) = threat;
        SQUAD(squad, 0x2c) = target;
        SQUAD(squad, 0x1c) = t;
        for (int32_t s = next; s != -1; s = next) {
            next = squad_next(s);
            int32_t kind = SQUAD(s, 0x10);
            if (s == squad || kind == 3)
                continue;
            squad_merge(squad, s, 0);
            if (kind == 2 || kind == 1 || kind == 6) {
                if (SQUAD(s, 0x1c) != -1)
                    task_finish(SQUAD(s, 0x1c));
                squad_idle(s);
            }
        }
        squad_attack_target(squad, target);
        TASK(t, 0x2c) = 6;
        ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013fe7c), start);
    }
    if (step == 6) {
        if (threat == -1 || target == -1 || !MEMBERS(squad)) {
            if (MEMBERS(squad))
                squad_merge(home, squad, 1);
            task_finish(t);
        } else {
            squad_attack_on(squad, target);
        }
    }
#undef MEMBERS
    return 1;
}

/* 0x1009f4f3: the computer player sells unit `id`: not one being changed (+0x3e bit 12)
 * or in states 'L', ' ' or '!' (+0x147) or 'L', ' ' (+0x148). The AI notes it (0xd); a
 * building with occupants (types 0x88-0x9f) ejects them, any other unit gets state 0x14 */
void __cdecl unit_ai_sell(uint16_t id)
{
    uint8_t *u;
    if (!id || !(u = I(uint8_t **, ISO_UNITS)[id]) || (P(uint32_t, u, 0x3e) >> 12 & 1))
        return;
    uint8_t a = P(uint8_t, u, 0x147), b = P(uint8_t, u, 0x148);
    if (a == 'L' || a == ' ' || a == '!' || b == 'L' || b == ' ')
        return;
    ai_unit_noted(id, 0xd);
    if (P(int32_t, u, 0x10) < 0x88 || P(int32_t, u, 0x10) > 0x9f)
        P(uint8_t, u, 0x148) = 0x14;
    else
        occupant_eject(id);
}

/* 0x1009ea7e: 1 for a unit that earns: power plant (0x50), refinery (0x5c), 0x7c, 0x80 */
int32_t __cdecl unit_is_economy(uint16_t id)
{
    uint8_t *u;
    if (!id || !(u = I(uint8_t **, ISO_UNITS)[id]))
        return 0;
    int32_t k = P(int32_t, u, 0x10);
    return k == 0x50 || k == 0x5c || k == 0x7c || k == 0x80;
}

/* 0x100645a1: the player's "Sell Order" task (type 0x11) for `mode`, a new one (list 7,
 * inactive, squad `squad`) when there is none */
int32_t __cdecl task_new_sell(int32_t player, int32_t squad, int32_t mode, int32_t steps)
{
    for (int32_t t = ai_list_first(player, 7); t != -1; t = task_next(t))
        if (TASK(t, 0x30) == 0x11 && TASK(t, 0x50) == mode)
            return t;
    int32_t n = task_new(player, 0x11, 7, steps);
    if (n != -1) {
        TASK(n, 0x20) = 0;
        TASK(n, 0x38) = squad;
        TASK(n, 0x50) = mode;
    }
    return n;
}

/* 0x100646c8: the "Sell Order" step: sells up to four of the squad's targets (+0x24, the
 * list following `target_next`). A mode of 0 or more sells targets of that kind; -1 sells
 * any, -2 only the earning ones, -3 only the others. With a negative mode, a target whose
 * unit is gone stops the walk from moving on: the original loops for ever there (kept). */
int32_t __cdecl task_sell(int32_t t)
{
    ai_timing_start();
    int32_t player = TASK(t, 8), squad = TASK(t, 0x38), mode = TASK(t, 0x50);
    uint32_t sold = 0;
    if (squad == -1)
        return 1;
    int32_t k = SQUAD(squad, 0x24);
    while (k != -1 && sold < 4) {
        uint32_t unit = (uint32_t)TARGET(k, 0x20);
        if (mode < 0) {
            if (!unit)
                continue; /* the original's endless loop */
            int32_t m = crt_abs(mode);
            if (m == 1 || (m == 2 && unit_is_economy((uint16_t)unit)) || (m == 3 && !unit_is_economy((uint16_t)unit))) {
                unit_ai_sell((uint16_t)unit);
                sold++;
            }
        } else if (unit && TARGET(k, 0x24) == mode) {
            unit_ai_sell((uint16_t)unit);
            sold++;
        }
        k = target_next(player, k);
        if (k != -1 && !TARGET(k, 0))
            k = -1;
    }
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x10140164), 0);
    return 1;
}

/* 0x1009ef64: 1 when unit `id` carries a virus (+0x3e bit 12) */
uint32_t __cdecl unit_has_virus(uint16_t id)
{
    uint8_t *u;
    if (!id || !(u = I(uint8_t **, ISO_UNITS)[id]))
        return 0;
    return P(uint32_t, u, 0x3e) >> 12 & 1;
}

/* 0x1009fc9a: unit `id` (types 0x10-0x13, not in states 'E' or '&') is sent to cure
 * structure `target` (types 0x40-0x87) of its virus: "NEW AI TARGET" goes to the debug
 * output, its own virus bit is cleared (+0x3e bit 12), the target goes in +0x17d, +0x193
 * bit 0 is set, +0xc2 cleared, and it gets action 0x41 (+0x195 bit 1 cleared) */
void __cdecl unit_send_cure(uint32_t id, uint32_t target)
{
    if (!id || !target || target == id)
        return;
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id], *s = I(uint8_t **, ISO_UNITS)[target];
    if (!u || !s)
        return;
    int32_t st = P(int32_t, s, 0xc), ut = P(int32_t, u, 0xc);
    if (st < 0x40 || st >= 0x88 || !(P(uint32_t, s, 0x3e) >> 12 & 1))
        return;
    if (ut < 0x10 || ut >= 0x14 || P(uint8_t, u, 0x147) == 'E' || P(uint8_t, u, 0x147) == '&')
        return;
    DebugStr((const char *)ORIG_PTR(0x10153ae4));
    P(uint32_t, u, 0x3e) &= ~0x1000u;
    P(int16_t, u, 0x17d) = (int16_t)target;
    P(uint16_t, u, 0x193) |= 1;
    P(uint32_t, u, 0xc2) = 0;
    unit_set_action(id, 0x41, 1, 0);
    if (P(uint8_t, u, 0x195) & 2)
        P(uint8_t, u, 0x195) ^= 2;
}

/* 0x10064919: the player's cure task (type 0x12) with its +0x12d squad, a new one (list 7,
 * active) when there is none */
int32_t __cdecl task_new_cure(int32_t player, int32_t steps)
{
    for (int32_t t = ai_list_first(player, 7); t != -1; t = task_next(t))
        if (TASK(t, 0x30) == 0x12)
            return t;
    int32_t n = task_new(player, 0x12, 7, steps);
    if (n != -1) {
        TASK(n, 0x20) = 1;
        int32_t sq = AIP(player, int32_t, 0x12d);
        TASK(n, 0x38) = sq;
        if (sq != -1)
            SQUAD(sq, 0x1c) = n;
    }
    return n;
}

/* 0x10064a75: the cure task's step; ends without +0x7a or a squad. It needs a free unit in
 * its squad (target +0x18 of -1): step 4 waits for one (then step 1); step 1 without one
 * asks for a unit of type 6 kind 4 when the player can build it (step 4) or ends; with
 * one, it looks through the player's squads (list 3) for a structure with a virus and sends
 * the unit to cure it (the unit's target +0x18 is the task; step 6, 1). Step 6 ends. */
int32_t __cdecl task_cure(int32_t t)
{
    int32_t player = TASK(t, 8), squad = TASK(t, 0x38), step = TASK(t, 0x2c);
    if (!AIP(player, int16_t, 0x7a) || squad == -1) {
        task_finish(t);
        return 0;
    }
    if (step == 4 || step == 1) {
        int32_t k = SQUAD(squad, 0x24);
        while (k != -1 && TARGET(k, 0x18) != -1)
            k = target_next(player, k);
        if (step == 4) {
            if (k != -1)
                TASK(t, 0x2c) = 1;
        } else if (k == -1) {
            if (can_build((uint8_t)player, 4, AIP(player, uint8_t, 0xd), 0)) {
                ai_request_unit(player, 6, 4, 10, t, 0, 10);
                TASK(t, 0x2c) = 4;
            } else {
                task_finish(t);
            }
            return 0;
        } else {
            for (int32_t s = ai_list_first(player, 3); s != -1; s = squad_next(s))
                for (int32_t m = SQUAD(s, 0x24); m != -1 && TARGET(m, 0x20); m = target_next(player, m))
                    if (unit_has_virus((uint16_t)TARGET(m, 0x20))) {
                        unit_send_cure((uint32_t)TARGET(k, 0x20), (uint32_t)TARGET(m, 0x20));
                        TARGET(k, 0x18) = t;
                        TASK(t, 0x2c) = 6;
                        return 1;
                    }
        }
    }
    if (step == 6)
        task_finish(t);
    return 0;
}

/* 0x10064e0c: a "Defense Suppression" task (type 0x14, list 7, active) for task `parent`'s
 * target (+0x44, kept in +0x5c; +0x60 the parent). -1 without one */
int32_t __cdecl task_new_suppress(int32_t player, int32_t parent, int32_t steps)
{
    if (parent == -1 || TASK(parent, 0x44) == -1)
        return -1;
    int32_t n = task_new(player, 0x14, 7, steps);
    if (n != -1) {
        TASK(n, 0x20) = 1;
        TASK(n, 0x5c) = TASK(parent, 0x44);
        TASK(n, 0x60) = parent;
        TASK(n, 0x44) = -1;
        TASK(n, 0x40) = -1;
    }
    return n;
}

/* 0x10064f4b: the "Defense Suppression" step: silences the defences near the parent
 * task's target. Without a parent it ends (the squad back into the reserves). A pending
 * unit (+0x48) joins the squad (and attacks while engaged). Step 1 finds an enemy near
 * the target (`sector_enemy_near`): its target record (+0x1b1) and that enemy's squad
 * (target +0x90 for the player); then it makes the squad (kind 2, list 2) and waits for
 * it (step 4). Step 4 attacks once the squad has arrived (priority 7) and is ready (step
 * 6). Step 6 goes back to step 1 when the squad or target is gone; else attacks on, and
 * after 300 ticks retreats into the reserves and ends. */
int32_t __cdecl task_suppress(int32_t t)
{
    uint32_t start = timeGetTime();
    uint32_t player = (uint32_t)TASK(t, 8);
    int32_t enemy = TASK(t, 0x40), squad = TASK(t, 0x38), spot = TASK(t, 0x5c), step = TASK(t, 0x2c);
    int32_t unit = TASK(t, 0x48), target = TASK(t, 0x44);
    int32_t home = AIP(player, int16_t, 0x135);
#define MEMBERS(s) P(int16_t, G(uint8_t *, 0x1018b608), (s) * 0x130 + 0x34)
    if (TASK(t, 0x60) == -1) {
        task_release((int32_t)player, t);
        if (squad != -1)
            squad_merge(home, squad, 1);
        task_finish(t);
        return 0;
    }
    if (unit != -1 && TARGET(unit, 0x20)) {
        squad_add_unit(squad, unit);
        TASK(t, 0x48) = -1;
        if (step == 6 && target != -1 && TARGET(target, 0x20))
            ai_unit_attack((uint32_t)TARGET(unit, 0x20), (uint32_t)TARGET(target, 0x20));
    }
    if (step == 1 && enemy == -1) {
        uint32_t id = spot == -1 ? 0 : (uint32_t)TARGET(spot, 0x20);
        if (id)
            id = (uint32_t)sector_enemy_near((int32_t)id, player);
        if (id) {
            target = P(int16_t, I(uint8_t **, ISO_UNITS)[id], 0x1b1);
            TASK(t, 0x44) = target;
            enemy = TARGET(target, (int32_t)player * 4 + 0x90);
        }
        if (enemy == -1)
            return 0;
        TASK(t, 0x40) = enemy;
        SQUAD(enemy, 0x1c) = t;
        TASK(t, 0x2c) = 4;
        if (squad == -1) {
            TASK(t, 0x38) = squad = squad_new((int32_t)player, 2, 2, 0);
            SQUAD(squad, 0x30) = enemy;
            SQUAD(squad, 0x1c) = t;
        }
    }
    if (step == 4) {
        if (enemy == -1) {
            TASK(t, 0x2c) = 1;
            return 0;
        }
        if (target == -1) {
            TASK(t, 0x40) = -1;
            TASK(t, 0x2c) = 1;
        } else if (squad_arrived(squad, 7) && squad_ready(squad)) {
            squad_attack_target(squad, target);
            TASK(t, 0x2c) = 6;
        }
    }
    if (step != 6)
        return 1;
    TASK(t, 0x68)++;
    if (!MEMBERS(squad) || target == -1) {
        TASK(t, 0x40) = -1;
        TASK(t, 0x2c) = 1;
        return 1;
    }
    squad_attack_on(squad, target);
    if (TASK(t, 0x68) > 300) {
        squad_retreat(squad);
        squad_merge(home, squad, 1);
        task_finish(t);
    }
#undef MEMBERS
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x10140378), start);
    return 1;
}

/* 0x1006559f: the player's task type 0x15 for unit type `type` (list 7, active), unless
 * there is one: then -1 */
int32_t __cdecl task_new_transport(int32_t player, int32_t type, int32_t steps)
{
    for (int32_t t = ai_list_first(player, 7); t != -1; t = task_next(t))
        if (TASK(t, 0x30) == 0x15 && TASK(t, 0x4c) == type)
            return -1;
    int32_t n = task_new(player, 0x15, 7, steps);
    if (n != -1) {
        TASK(n, 0x20) = 1;
        TASK(n, 0x4c) = type;
    }
    return n;
}

#define UNIT_OF(k) I(uint8_t **, ISO_UNITS)[TARGET(k, 0x20)]

/* 0x100656bb: the transport task's step (type 0x15, unit type +0x4c): an APC (target kind 8)
 * in its own squad. The side (+0xd, or the APC's type 0x20-0x23) decides what it does:
 * side 1 picks up a free soldier of the reserves (types 0x18-0x2c but 0x20, or 0x38; not
 * 'E', +0x84 clear) with `order_type21`; sides 0 and 3 attack a threat of the task's type
 * with it; side 2 boards soldiers (+0x6c of them: the APC's capacity, or 6) into it from
 * the +0x12d squad (two, for a type above 0xf, else a unit is asked for) and the reserves
 * (kinds below 5 but 2), sends it off when it is full or holds 4 (step 0xb), digs it to
 * the target when loaded (`digger_dig_to`: the side 2 APC is the Scorp X-Tech digger; step 5
 * once it is moving, state 0x11). Step 0xc (unloaded) hands
 * the APC back to the +0x131 squad and the squad attacks or goes back to the reserves.
 * Steps 1 and 4 look for a free APC in +0x131 (a unit is asked for without one, step 4)
 * and take it into the squad (step 2). Step 6 ends the task once the APC is gone. Without
 * the +0x131 squad the task ends; when the squad's first target is not an APC, the squad
 * goes back to the reserves and the task ends. */
int32_t __cdecl task_transport(int32_t t)
{
    uint32_t player = (uint32_t)TASK(t, 8);
    uint32_t side = AIP(player, uint8_t, 0xd);
    int32_t pool = AIP(player, int32_t, 0x131), home = AIP(player, int16_t, 0x135), extra = AIP(player, int32_t, 0x12d);
    int32_t squad = TASK(t, 0x38), type = TASK(t, 0x4c), target = TASK(t, 0x44), threat = TASK(t, 0x40);
    int32_t apc = squad == -1 ? -1 : SQUAD(squad, 0x24), step = TASK(t, 0x2c);
    int32_t n = 0, voice = 0;
    uint8_t *v = apc == -1 ? NULL : UNIT_OF(apc);
    if (pool == -1) {
        task_finish(t);
        return 0;
    }
    if (v)
        switch (P(int32_t, v, 0xc)) {
        case 0x20: side = 0; break;
        case 0x21: side = 1; break;
        case 0x22: side = 2; break;
        case 0x23: side = 3; break;
        }
    if (squad != -1 && (apc == -1 || TARGET(apc, 0x24) != 8)) {
        squad_merge(home, squad, 1);
        task_finish(t);
        return 0;
    }
    int32_t pending = TASK(t, 0x48);
    if (pending != -1) {
        squad_add_unit(pool, pending);
        TASK(t, 0x48) = -1;
        TASK(t, 0x2c) = 1;
    }
    if (step == 4) {
        for (apc = SQUAD(pool, 0x24); apc != -1 && TARGET(apc, 0x18) != -1;)
            apc = target_next((int32_t)player, apc);
        if (apc != -1) {
            TASK(t, 0x2c) = 1;
            step = 1;
        }
    }
    if (step == 1) {
        if (apc == -1)
            apc = SQUAD(pool, 0x24);
        while (apc != -1 && TARGET(apc, 0x18) != -1)
            apc = target_next((int32_t)player, apc);
        if (squad == -1) {
            TASK(t, 0x38) = squad = squad_new((int32_t)player, 2, 2, 0);
            SQUAD(squad, 0x30) = -1;
            SQUAD(squad, 0x1c) = t;
        }
        if (apc == -1) {
            ai_request_unit((int32_t)player, 6, 8, 10, t, 0, 10);
            TASK(t, 0x2c) = 4;
            return 0;
        }
        squad_take(apc, squad);
        TARGET(apc, 0x18) = t;
        TASK(t, 0x2c) = 2;
        uint8_t *a = UNIT_OF(apc);
        TASK(t, 0x6c) = a ? P(int32_t, P(uint8_t *, a, 0x32), 0xe0) : 6;
        step = 2;
    }
    if (step == 2) {
        if (!P(int16_t, G(uint8_t *, 0x1018b608), squad * 0x130 + 0x34)) {
            task_finish(t);
            return 0;
        }
        if (threat == -1 || side == 2) {
            if (side == 1) {
                target = SQUAD(home, 0x24);
                while (target != -1) {
                    uint8_t *u = TARGET(target, 0x20) ? UNIT_OF(target) : NULL;
                    if (u) {
                        int32_t k = P(int32_t, u, 0x10);
                        if (((k >= 0x18 && k <= 0x2c && k != 0x20) || k == 0x38) && P(uint8_t, u, 0x147) != 'E' &&
                            !P(int32_t, u, 0x84))
                            break;
                    }
                    target = target_next((int32_t)player, target);
                }
                TASK(t, 0x44) = target;
                if (target != -1 && TARGET(target, 0x20) && TARGET(apc, 0x20)) {
                    order_type21((uint32_t)TARGET(apc, 0x20), (uint16_t)TARGET(target, 0x20), &voice);
                    TASK(t, 0x2c) = 6;
                }
            }
            if (side != 1) {
                if (threat == -1)
                    threat = type < 1 ? -1 : squad_pick_with(player, (uint32_t)type);
                if (threat != -1) {
                    target = SQUAD(threat, 0x2c) == -1 ? target_pick(threat, type, squad) : SQUAD(threat, 0x2c);
                    TASK(t, 0x40) = threat;
                    TASK(t, 0x44) = target;
                    SQUAD(squad, 0x30) = threat;
                    SQUAD(squad, 0x2c) = target;
                    SQUAD(threat, 0x1c) = t;
                    if (side == 3 || side == 0) {
                        TASK(t, 0x2c) = 6;
                        apc = SQUAD(squad, 0x24);
                        ai_unit_attack((uint32_t)TARGET(apc, 0x20), (uint32_t)TARGET(target, 0x20));
                    }
                    if (side == 2) {
                        apc = SQUAD(squad, 0x24);
                        if (TASK(t, 0x6c) <= (int32_t)P(uint16_t, G(uint8_t *, 0x1018b608), squad * 0x130 + 0x34)) {
                            TASK(t, 0x2c) = 0xb;
                            cargo_queue_go((uint32_t)TARGET(apc, 0x20));
                            return 1;
                        }
                        n = 0;
                        if (type > 0xf) {
                            int32_t k = SQUAD(extra, 0x24);
                            if (k == -1) {
                                ai_request_unit((int32_t)player, 6, 4, 7, t, 0, 10);
                            } else {
                                squad_take(k, squad);
                                order_board((uint32_t)TARGET(k, 0x20), (uint32_t)TARGET(apc, 0x20), NULL);
                                n++;
                                k = SQUAD(extra, 0x24);
                                if (k != -1) {
                                    squad_take(k, squad);
                                    order_board((uint32_t)TARGET(k, 0x20), (uint32_t)TARGET(apc, 0x20), NULL);
                                    n++;
                                }
                            }
                        }
                        for (int32_t k = SQUAD(home, 0x24), next; k != -1 && n < TASK(t, 0x6c); k = next) {
                            next = target_next((int32_t)player, k);
                            if ((uint32_t)TARGET(k, 0x24) < 5 && TARGET(k, 0x24) != 2) {
                                squad_take(k, squad);
                                order_board((uint32_t)TARGET(k, 0x20), (uint32_t)TARGET(apc, 0x20), NULL);
                                n++;
                            }
                        }
                        if (n > 3) {
                            TASK(t, 0x6c) = n;
                            TASK(t, 0x2c) = 0xb;
                            cargo_queue_go((uint32_t)TARGET(apc, 0x20));
                        }
                    }
                }
            }
        }
    }
    uint8_t *a;
    if (step == 0xb && (a = UNIT_OF(apc)) && TASK(t, 0x6c) <= (int32_t)P(uint8_t, a, 0xf3)) {
        uint8_t *to = target == -1 ? NULL : UNIT_OF(target);
        if (!to || target == -1) {
            TASK(t, 0x2c) = 2;
        } else {
            digger_dig_to((uint32_t)TARGET(apc, 0x20), P(int16_t, to, 0x52), P(int16_t, to, 0x54), 1);
            if (P(uint8_t, a, 0x197) == 0x11)
                TASK(t, 0x2c) = 5;
        }
    }
    if (step == 0xc) {
        TASK(t, 0x10) = 2;
        a = UNIT_OF(apc);
        if (a && !P(uint8_t, a, 0xf3)) {
            squad_take(apc, pool);
            if (target == -1 || !TARGET(target, 0x20)) {
                TARGET(apc, 0x18) = -1;
                squad_setup_defense(squad);
                squad_merge(home, squad, 1);
            } else {
                squad_attack_target(squad, target);
                SQUAD(squad, 0x1c) = -1;
            }
            task_finish(t);
            return 0;
        }
    }
    if (step == 6) {
        int32_t k = SQUAD(squad, 0x24);
        if (k == -1 || TARGET(k, 0x24) != 8) {
            task_finish(t);
        } else if (side == 1) {
            if (target == -1 || P(int32_t, UNIT_OF(target), 0x84))
                TASK(t, 0x2c) = 2;
        } else if (threat == -1 || target == -1) {
            TARGET(k, 0x18) = -1;
            squad_retreat(squad);
            squad_merge(pool, squad, 1);
            task_finish(t);
        }
    }
    (void)voice;
    return 0;
}
#undef UNIT_OF

/* 0x1009db4a: a unit's target (+0x17d), 0 without a unit. Not reached by a test. */
uint16_t __cdecl unit_target_of(uint16_t id)
{
    uint8_t *u = id ? I(uint8_t **, ISO_UNITS)[id] : NULL;
    return u ? P(uint16_t, u, 0x17d) : 0;
}

/* 0x100c297e: every unit of squad `s` (while its target record has a unit) moves to (x, y)
 * as member 1, 2, ... of the squad's size; the squad's state 5. Not reached by a test. */
int32_t __cdecl squad_move_to(int32_t s, int32_t x, uint32_t y)
{
    uint16_t n = P(uint16_t, G(uint8_t *, 0x1018b608), s * 0x130 + 0x34);
    int32_t player = SQUAD(s, 0x20), k = 1;
    for (int32_t m = SQUAD(s, 0x24); m != -1 && TARGET(m, 0x20); m = target_next(player, m), k++)
        unit_move_ai((uint32_t)TARGET(m, 0x20), x, y, n, k);
    SQUAD(s, 0x14) = 5;
    return 0;
}

/* 0x100932d4: squad `s` returns to base: each of its units sent (`ai_send_to_base` with
 * `squad`, `n` and the squad's size), +0x128 cleared, state 5. Not reached by a test. */
void __cdecl squad_return_to_base(int32_t s, int32_t squad, uint32_t n)
{
    uint32_t start = timeGetTime();
    int32_t player = SQUAD(s, 0x20);
    uint16_t size = P(uint16_t, G(uint8_t *, 0x1018b608), s * 0x130 + 0x34);
    SQUAD(s, 0x128) = 0;
    for (int32_t m = SQUAD(s, 0x24); m != -1; m = target_next(player, m))
        ai_send_to_base(m, squad, n, size, 1);
    SQUAD(s, 0x14) = 5;
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x10152958), start);
}

/* 0x1009350e: the base calls for help: when the threatening squad `threat` (+0x118) is
 * stronger than `squad`, a free squad of kind 1 of the player (list 2, no task, not in
 * states 6 or 9) moves to where the threat's first unit's target is (its sector +0x1b1)
 * and takes the threat (+0x30, state 6): 1. Otherwise 0. Not reached by a test. */
int32_t __cdecl base_call_help(int32_t base, int32_t squad, int32_t threat)
{
    ai_timing_start();
    int32_t player = SQUAD(base, 0x20);
    if (SQUAD(squad, 0x118) >= SQUAD(threat, 0x118))
        return 0;
    int32_t first = SQUAD(threat, 0x24);
    uint32_t target = TARGET(first, 0x20) ? unit_target_of((uint16_t)TARGET(first, 0x20)) : 0;
    int16_t sector = -1;
    if (target)
        sector = P(int16_t, I(uint8_t **, ISO_UNITS)[target], 0x1b1);
    if (sector == -1)
        return 0;
    int32_t x = unit_x((uint16_t)target);
    uint32_t y = (uint32_t)unit_y((uint16_t)target);
    for (int32_t s = ai_list_first(player, 2); s != -1; s = squad_next(s))
        if (SQUAD(s, 0x1c) == -1 && SQUAD(s, 0x10) == 1 && SQUAD(s, 0x14) != 6 && SQUAD(s, 0x14) != 9) {
            squad_move_to(s, x, y);
            SQUAD(s, 0x30) = threat;
            SQUAD(s, 0x14) = 6;
            return 1;
        }
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x10152988), 0);
    return 0;
}

/* 0x10092dfc: the repair mode of base squad `s`'s structures (when +0x12c): 0 repair the
 * damaged ones automatically, 1 all automatically, 2 none, 3 repair all now, 4 now the
 * earning ones, 5 now the others; then, with +0x7a, the virus cure task. Not reached by a
 * test. */
int32_t __cdecl squad_repair_mode(int32_t s, int32_t mode)
{
    uint32_t start = timeGetTime();
    int32_t player = SQUAD(s, 0x20);
    if (!SQUAD(s, 300))
        return 0;
    for (int32_t k = SQUAD(s, 0x24); k != -1; k = target_next(player, k)) {
        uint32_t id = (uint32_t)TARGET(k, 0x20);
        uint8_t *u = id ? I(uint8_t **, ISO_UNITS)[id] : NULL;
        if (!u)
            continue;
        switch (mode) {
        case 0: struct_set_repair(id, 0, P(int16_t, u, 0xd6) < (int16_t)unit_max_health(u, 0)); break;
        case 1: struct_set_repair(id, 0, 1); break;
        case 2:
            struct_set_repair(id, 0, 0);
            ai_repair_stop(id);
            break;
        case 3:
            struct_set_repair(id, 1, 0);
            ai_repair_start(id);
            break;
        case 4:
            if (unit_is_economy((uint16_t)id)) {
                struct_set_repair(id, 1, 0);
                ai_repair_start(id);
            }
            break;
        case 5:
            if (!unit_is_economy((uint16_t)id)) {
                struct_set_repair(id, 1, 0);
                ai_repair_start(id);
            }
            break;
        }
    }
    if (AIP(player, int16_t, 0x7a))
        task_new_cure(player, 10);
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x10152904), start);
    return 0;
}

/* 0x1009228f: the player's first squad with units (list 3) becomes its base squad (+0x123)
 * and the base squad of its builds; -1 when there is none. Not reached by a test. */
int32_t __cdecl base_squad_pick(int32_t player)
{
    for (int32_t s = ai_list_first(player, 3); s != -1; s = squad_next(s))
        if (P(int16_t, G(uint8_t *, 0x1018b608), s * 0x130 + 0x34)) {
            ai_set_base_squad(player, s);
            AIP(player, int16_t, 0x123) = (int16_t)s;
            return s;
        }
    return -1;
}

/* 0x10093752: the computer player `player` lost structure `id` ("Maybe Replace lost
 * struct"): without a base squad with units, one is picked first. A lost structure (not a
 * power plant, 0x50; a player that rebuilds, +0x6a; not a target of kind 0xd; not a
 * building with occupants) whose base squad is gone or has units is asked for again
 * (`ai_request_unit`: type 3 for walls, gates, buildings with occupants and pads, else 4;
 * the target's kind; priority 3 when its squad is attacked or its +0xe8 threat flag set,
 * else 5; by the player's first build task of type 0xb), at its place. A lost refinery of
 * a player with no other (+0xda) gets top priority (10, the other builds at most 3) and its
 * four special builds (+0x13f, +0x13b, +0x147, +0x143) are cancelled. The new task, or -1.
 * Not reached by a test. */
int32_t __cdecl structure_lost(uint32_t id, int32_t player)
{
    timeGetTime();
    uint8_t *u = id ? I(uint8_t **, ISO_UNITS)[id] : NULL;
    int32_t target = u ? P(int16_t, u, 0x1b1) : -1, prio = 5, t = -1;
    if (AIP(player, int16_t, 0x123) == -1 || !P(int16_t, G(uint8_t *, 0x1018b608), AIP(player, int16_t, 0x123) * 0x130 + 0x34))
        base_squad_pick(player);
    if (!u || P(int32_t, u, 0x10) == 0x50 || AIP(player, int32_t, 0xc + 0x5e) < 1 || TARGET(target, 0x10) == 0xd)
        return -1;
    int32_t type = P(int32_t, u, 0xc);
    if (type >= 0x88 && type <= 0x9f)
        return -1;
    int32_t squad = TARGET(target, 0x114);
    if (squad != -1 && !P(int16_t, G(uint8_t *, 0x1018b608), squad * 0x130 + 0x34))
        return -1;
    int32_t how = ((type > 0x3f && type < 0x50) || (type > 0x83 && type < 0x88) || (type > 99 && type < 0x68)) ? 3 : 4;
    int32_t by = ai_list_first(player, 7);
    while (by != -1 && TASK(by, 0x30) != 0xb)
        by = task_next(by);
    t = ai_request_unit(player, how, TARGET(target, 0x24), (uint32_t)prio, by, 1, 4);
    if (t != -1) {
        TASK(t, 0x38) = squad;
        prio = 5;
        if (squad == -1 || ai_squad_attacked(player, SQUAD(squad, 0x18)) || ai_squad_flag_e8(player, SQUAD(squad, 0x18)))
            prio = 3;
        TASK(t, 0x28) = prio;
        TASK(t, 0x54) = unit_x((uint16_t)id);
        TASK(t, 0x58) = unit_y((uint16_t)id);
        TASK(t, 0x50) = by;
        if (type / 4 == 0x17 && !AIP(player, int16_t, 0xc + 0xce)) {
            for (int32_t k = ai_list_first(player, 8); k != -1; k = task_next(k))
                if ((uint32_t)TASK(k, 0x28) > 3)
                    TASK(k, 0x28) = 3;
            TASK(t, 0x28) = 10;
            static const int16_t slots[4] = {0x133, 0x12f, 0x13b, 0x137};
            for (int i = 0; i < 4; i++) {
                int32_t *slot = &AIP(player, int32_t, 0xc + slots[i]);
                if (*slot != -1) {
                    cancel_build(player, TASK(*slot, 0x4c), AIP(player, uint8_t, 0xd));
                    *slot = -1;
                }
            }
        }
    }
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x10152a4c), 0);
    return t;
}

/* 0x1009fe2b: the computer player upgrades structure `id`: one at level 1 (not being
 * changed, +0x3e bit 8), whose type has an upgrade (table 0x1980), when it may repair
 * that kind: the upgrade is asked for. Not reached by a test. */
void __cdecl ai_upgrade_unit(uint32_t id)
{
    uint8_t *u = (id & 0xffff) ? I(uint8_t **, ISO_UNITS)[id & 0xffff] : NULL;
    if (!u || P(int32_t, u, 0xc) <= 0x3f || (P(uint32_t, u, 0x3e) >> 8 & 1) || P(uint8_t, u, 0x30) != 1)
        return;
    uint8_t *t = I(uint8_t *, 0x1980);
    if (P(int32_t, P(uint8_t *, t, 0), P(int32_t, t, 0x2c) * (P(int32_t, u, 0xc) - 0x40) * 4) == -1)
        return;
    if (can_repair((uint8_t)P(int32_t, u, 0x10), P(uint8_t, u, 0x14)))
        net_send_upgrade(id);
}
