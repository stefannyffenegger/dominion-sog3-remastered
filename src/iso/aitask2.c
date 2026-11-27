/* The game logic, 0x100638c3-0x10066837: two more of the AI's tasks and the functions that
 * create them: attacking a threat (type 8) and implanting a virus (type 0x13). A task's
 * state is at +0x2c: 1 starting, 2 gathering, 4 waiting for its group, 5 in transit
 * (retreating), 6 engaged. */
#include "iso_core.h"
#include "aitasks.h"
#include "aibuild.h"
#include "ailists.h"
#include "squadpick.h"
#include "squadtarget.h"
#include "squadlist.h"
#include "targets.h"
#include "unitinfo.h"
#include "aitask2.h"

#define TASKS G(uint8_t *, 0x1018b600)
#define AI G(uint8_t *, 0x1018b604)
#define SQUADS G(uint8_t *, 0x1018b608)
#define TARGETS G(uint8_t *, 0x1018b610)
#define TASK(i, off) P(int32_t, TASKS, (i) * 0x74 + (off))
#define SQUAD(s, off) P(int32_t, SQUADS, (s) * 0x130 + (off))
#define SQUAD_UNITS(s) P(uint16_t, SQUADS, (s) * 0x130 + 0x34)
#define TARGET(t, off) P(int32_t, TARGETS, (t) * 0x120 + (off))
#define PLAYER(p, type, off) P(type, AI, (p) * 0x143 + (off))
#define HOME_SQUAD(p) PLAYER(p, int16_t, 0x135)

#define debug_print ORIG(int32_t(__cdecl *)(int32_t, const char *, ...), 0x10095e98)
#define ai_timing_log ORIG(void(__cdecl *)(int, const char *, uint32_t), 0x1009626b)
#define unit_guard ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x1009f71f)
#define unit_infect ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x1009f8ec)
#define target_pick ORIG(int32_t(__cdecl *)(int32_t, uint32_t, int32_t), 0x1004db61)
#define task_new_escort ORIG(int32_t(__cdecl *)(int32_t, int32_t, int32_t), 0x10064e0c)
#define squad_take ORIG(void(__cdecl *)(int32_t, int32_t), 0x100c179d)
#define squad_merge ORIG(int32_t(__cdecl *)(int32_t, int32_t, int32_t), 0x100c1858)
#define squad_ready ORIG(int(__cdecl *)(int32_t), 0x100c200a)
#define squad_attack_target ORIG(void(__cdecl *)(int32_t, int32_t), 0x100c21e9)
#define squad_attack_on ORIG(void(__cdecl *)(int32_t, int32_t), 0x100c23c8)
#define squad_go_to_target ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x100c2765)
#define squad_retreat ORIG(int32_t(__cdecl *)(int32_t), 0x100c2858)
#define squad_set_target ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x100c2a7e)
#define squad_arrived ORIG(int(__cdecl *)(int32_t, int32_t), 0x100c2c0d)

/* 0x100638c3: an attack task for the player against squad `threat` (-1: none; its target
 * +0x2c is taken), aimed at units of kind `kind` (0: the highest threat). -1 when one is
 * already attacking that squad */
int32_t __cdecl task_new_attack(int32_t player, int32_t threat, int32_t kind, int32_t steps)
{
    for (int32_t t = ai_list_first(player, 7); t != -1; t = task_next(t))
        if (TASK(t, 0x30) == 8 && TASK(t, 0x40) == threat)
            return -1;
    char buf[0x1c];
    const char *name = kind ? unit_type_name(kind, buf) : (const char *)ORIG_PTR(0x1013fef0); /* "Highest Threat" */
    /* "CREATE ATTACK THREAT ORDER: Player %i, Target type %s threat group %i" */
    debug_print(0x10, (const char *)ORIG_PTR(0x1013ff00), player, name, threat);
    int32_t t = task_new(player, 8, 7, steps);
    if (t != -1) {
        TASK(t, 0x20) = 1;
        TASK(t, 0x40) = threat;
        TASK(t, 0x44) = threat == -1 ? -1 : SQUAD(threat, 0x2c);
        TASK(t, 0x4c) = kind;
    }
    return t;
}

/* drops the escort task's link (+0x60) back to this one */
static void unlink_escort(int32_t escort)
{
    if (escort != -1)
        TASK(escort, 0x60) = -1;
}

/* 0x10063a72: the attack task. Its group (+0x38) goes after the threat squad (+0x40) and its
 * target (+0x44); a unit sent to it (+0x48) joins the group. With the threat gone it starts
 * over, picking another squad to attack (0x1004d8a6 or 0x1004dd72) or retreating to the home
 * squad (+0x135). After 300 engaged steps, or when its group dies, it ends. 0 while in
 * transit, else 1 */
int32_t __cdecl task_attack(int32_t t)
{
    uint32_t start = timeGetTime();
    int32_t player = TASK(t, 8), threat = TASK(t, 0x40), group = TASK(t, 0x38);
    uint32_t kind = (uint32_t)TASK(t, 0x4c);
    int32_t state = TASK(t, 0x2c), joining = TASK(t, 0x48), target = TASK(t, 0x44), escort = TASK(t, 0x6c);
    if (target != -1 && !TARGET(target, 0x20)) {
        target = -1;
        TASK(t, 0x44) = -1;
    }
    if (joining != -1 && TARGET(joining, 0x20)) {
        squad_add_unit(group, joining);
        TASK(t, 0x48) = -1;
        if (state == 6 && target != -1)
            unit_guard((uint32_t)TARGET(joining, 0x20), (uint32_t)TARGET(target, 0x20));
    }
    if (threat != -1 && !SQUAD_UNITS(threat)) {
        SQUAD(threat, 0x1c) = -1;
        threat = -1;
        TASK(t, 0x40) = -1;
    }
    if (threat == -1)
        state = 1;
    if (state == 1) {
        TASK(t, 0x68) = 0;
        if (group == -1) {
            group = squad_new(player, 2, 2, 0);
            TASK(t, 0x38) = group;
            SQUAD(group, 0x30) = threat;
            SQUAD(group, 0x1c) = t;
        }
        if (threat == -1) {
            task_release(player, t);
            unlink_escort(escort);
            SQUAD(group, 0x30) = -1;
            squad_merge(HOME_SQUAD(player), group, 1);
            TASK(t, 0x44) = -1;
            TASK(t, 0x2c) = 6;
            task_finish(t);
            ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013ff48), start); /* "Attack Order (threat group dead) - " */
        } else {
            SQUAD(threat, 0x1c) = t;
            if (target == -1 || !TARGET(target, 0x20))
                target = target_pick(threat, kind, group);
            else
                squad_set_target(group, target);
            TASK(t, 0x44) = target;
            TASK(t, 0x2c) = 4;
        }
    }
    if (state == 4) {
        if (threat == -1) {
            squad_retreat(group);
            squad_merge(HOME_SQUAD(player), group, 1);
            task_finish(t);
            return 0;
        }
        if (target == -1) {
            TASK(t, 0x2c) = 1;
        } else {
            if (squad_arrived(group, 7) && squad_ready(group)) {
                squad_attack_target(group, target);
                TASK(t, 0x2c) = 6;
                /* "THREAT engaged: Player %i Attack group %i (units %i), threat group %i,(units %i) " */
                debug_print(0x10, (const char *)ORIG_PTR(0x1013ff6c), player, group, SQUAD_UNITS(group), threat,
                            SQUAD_UNITS(threat));
            }
            if (PLAYER(player, int32_t, 0x6a) > 2 && TASK(t, 0x6c) == -1)
                TASK(t, 0x6c) = task_new_escort(player, t, 5);
        }
    }
    if (state == 6) {
        TASK(t, 0x68)++;
        if (group == -1 || !SQUAD_UNITS(group)) {
            task_finish(t);
            unlink_escort(escort);
            ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013ffc0), start); /* "Attack Order (attack group dead) Removing - " */
            return 1;
        }
        if (target == -1) {
            if (threat == -1) {
                threat = kind ? squad_pick_with((uint32_t)player, kind) : squad_pick_attack((uint32_t)player, 1, 0);
                if (threat == -1) {
                    /* "THREAT EMPTY, INITIATING RETREAT of Attack Group %i: Player %i, threat group %i" */
                    debug_print(0x10, (const char *)ORIG_PTR(0x1013fff0), group, player, threat);
                    SQUAD(group, 0x30) = -1;
                    squad_retreat(group);
                    TASK(t, 0x2c) = 5;
                    squad_merge(HOME_SQUAD(player), group, 1);
                } else {
                    TASK(t, 0x40) = threat;
                    SQUAD(group, 0x30) = threat;
                    SQUAD(group, 0x2c) = SQUAD(threat, 0x2c);
                    TASK(t, 0x44) = SQUAD(threat, 0x2c);
                    TASK(t, 0x50) = -1;
                    TASK(t, 0x2c) = 1;
                    SQUAD(threat, 0x1c) = t;
                    if (TASK(t, 0x44) != -1)
                        squad_attack_on(group, TASK(t, 0x44));
                }
            } else {
                target = target_pick(TASK(t, 0x40), kind, group);
                TASK(t, 0x44) = target;
                squad_attack_target(group, target);
            }
        }
        if (PLAYER(player, int32_t, 0x6a) > 2 && TASK(t, 0x6c) == -1)
            TASK(t, 0x6c) = task_new_escort(player, t, 5);
        squad_attack_on(group, target);
        if (TASK(t, 0x68) > 300) {
            squad_retreat(group);
            TASK(t, 0x2c) = 5;
            squad_merge(HOME_SQUAD(player), group, 1);
            task_finish(t);
            unlink_escort(escort);
            /* "ALERT: Attack Order %i Cancelled after 300 engaged iterations." */
            debug_print(0x10, (const char *)ORIG_PTR(0x10140044), t);
        }
        ai_timing_log(0x10, (const char *)ORIG_PTR(0x10140084), start); /* "Attack Order (engaged) - " */
        return 1;
    }
    if (state == 5) {
        if ((uint32_t)SQUAD_UNITS(group) <= (uint32_t)SQUAD(group, 0x128)) {
            /* "ATTACK GROUP %i,  Player %i, (its threat group %i) reaches rendezvous" */
            debug_print(0x10, (const char *)ORIG_PTR(0x101400a0), group, player, threat);
            task_finish(t);
            squad_merge(HOME_SQUAD(player), group, 1);
            unlink_escort(escort);
        }
        ai_timing_log(0x10, (const char *)ORIG_PTR(0x101400e8), start); /* "Attack Order (in transit) - " */
        return 0;
    }
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x10140108), start); /* "Attack Order (initing/building) - " */
    return 1;
}

/* 0x1006671b: a task for the player to implant a virus in a structure of kind `kind`. -1
 * when one exists for that kind */
int32_t __cdecl task_new_virus(int32_t player, int32_t kind, int32_t steps)
{
    for (int32_t t = ai_list_first(player, 7); t != -1; t = task_next(t))
        if (TASK(t, 0x30) == 0x13 && TASK(t, 0x4c) == kind)
            return -1;
    char buf[0x1c];
    /* "CREATE IMPLANT VIRUS ORDER: Player %i, against type %s" */
    debug_print(0x10, (const char *)ORIG_PTR(0x10140408), player, unit_type_name(kind, buf));
    int32_t t = task_new(player, 0x13, 7, steps);
    if (t != -1) {
        TASK(t, 0x20) = 1;
        TASK(t, 0x4c) = kind;
    }
    return t;
}

/* the first target from `g` on that no task holds (+0x18) */
static int32_t free_target(uint32_t player, int32_t g)
{
    while (g != -1 && TARGET(g, 0x18) != -1)
        g = target_next((int32_t)player, g);
    return g;
}

/* 0x10066837: the implant virus task. It needs the player's engineer squad (+0x12d); it
 * takes a free engineer (target kind 4) into its group, asking for one to be built (kind 4)
 * when there is none; fills the group up to 4 from the home squad; then sends it at a squad
 * with units of the kind (0x1004dd72) and has the engineer infect that squad's target
 * (0x1009f8ec). Once the engineer or target is gone, the group goes home and the task ends.
 * Returns 0 */
int32_t __cdecl task_virus(int32_t t)
{
    uint32_t player = (uint32_t)TASK(t, 8);
    int32_t home = HOME_SQUAD(player), engineers = PLAYER(player, int32_t, 0x12d);
    int32_t group = TASK(t, 0x38), kind = TASK(t, 0x4c), target = TASK(t, 0x44), threat = TASK(t, 0x40);
    int32_t eng = group == -1 ? -1 : SQUAD(group, 0x24);
    int32_t state = TASK(t, 0x2c);
    if (engineers == -1) {
        task_finish(t);
        return 0;
    }
    if (TASK(t, 0x48) != -1) {
        squad_add_unit(engineers, TASK(t, 0x48));
        TASK(t, 0x48) = -1;
        TASK(t, 0x2c) = 1;
    }
    if (state == 4) {
        eng = free_target(player, SQUAD(engineers, 0x24));
        if (eng != -1) {
            TASK(t, 0x2c) = 1;
            state = 1;
            /* "Implant Virus Order %i: Player %i. Engineer acquired " */
            debug_print(0x10, (const char *)ORIG_PTR(0x10140440), t, player, eng);
        }
    }
    if (state == 1) {
        if (eng == -1)
            eng = SQUAD(engineers, 0x24);
        eng = free_target(player, eng);
        if (group == -1) {
            group = squad_new((int32_t)player, 2, 2, 0);
            TASK(t, 0x38) = group;
            SQUAD(group, 0x30) = -1;
            SQUAD(group, 0x1c) = t;
        }
        if (eng == -1) {
            ai_request_unit((int32_t)player, 6, 4, 10, t, 0, 10);
            TASK(t, 0x2c) = 4;
            return 0;
        }
        squad_take(eng, group);
        TARGET(eng, 0x18) = t;
        TASK(t, 0x2c) = 2;
        state = 2;
    }
    if (state == 2) {
        if (!SQUAD_UNITS(group) || TARGET(eng, 0x24) != 4) {
            TASK(t, 0x2c) = 6;
            return 0;
        }
        for (int32_t g = SQUAD(home, 0x24); g != -1 && SQUAD_UNITS(group) < 4;) {
            int32_t next = target_next((int32_t)player, g);
            squad_take(g, group);
            g = next;
        }
        if (SQUAD_UNITS(group) > 3) {
            threat = kind < 1 ? -1 : squad_pick_with(player, (uint32_t)kind);
            if (threat != -1) {
                target = SQUAD(threat, 0x2c);
                TASK(t, 0x40) = threat;
                TASK(t, 0x44) = target;
                SQUAD(group, 0x30) = threat;
                SQUAD(group, 0x2c) = target;
                SQUAD(threat, 0x1c) = t;
                /* "Implant Virus Order %i: Player %i. Target %i, group %i, acquired " */
                debug_print(0x10, (const char *)ORIG_PTR(0x10140478), t, player, target, threat);
                squad_go_to_target(group, eng);
                unit_infect((uint32_t)TARGET(eng, 0x20), (uint32_t)TARGET(target, 0x20));
                TASK(t, 0x2c) = 6;
            }
        }
    }
    if (state == 6) {
        if (eng == -1 || TARGET(eng, 0x24) != 4) {
            /* "Implant Virus Order %i: Player %i. No more engineer. Mission Complete" */
            debug_print(0x10, (const char *)ORIG_PTR(0x101404bc), t, player);
            squad_retreat(group);
            squad_merge(home, group, 1);
            task_finish(t);
        } else if (threat == -1 || target == -1) {
            /* "Implant Virus Order %i: Player %i. Target Lost. Mission Complete" */
            debug_print(0x10, (const char *)ORIG_PTR(0x10140504), t, player);
            TARGET(eng, 0x18) = -1;
            squad_retreat(group);
            squad_take(eng, engineers);
            squad_merge(home, group, 1);
            task_finish(t);
        }
    }
    return 0;
}
