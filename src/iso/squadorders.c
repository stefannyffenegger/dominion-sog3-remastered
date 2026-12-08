/* The game logic, 0x100c21e9-0x100c25d2 and 0x100c2765-0x100c2d66: a computer player's
 * squad orders: attacking a target, guarding a unit, retreating, the units it wants, and
 * whether it has them (squads: 0x130-byte records at G(0x1018b608), +0x14 its order, +0x1c
 * its task, +0x2c its target, +0x38 its units by kind, +0x8a the units it wants by kind;
 * targets: 0x120-byte records at G(0x1018b610), +0x20 the unit, +0x24 its kind). */
#include "iso_core.h"
#include "debugtime.h"
#include "unitinfo.h"
#include "targets.h"
#include "orders2.h"
#include "playerinfo.h"
#include "aibase.h"
#include "aibuild.h"
#include "squadmerge.h"
#include "squadorders.h"

#define SQUAD(k) (GP(uint8_t *, 0x1018b608) + (k) * 0x130)
#define TARGET(t) (GP(uint8_t *, 0x1018b610) + (t) * 0x120)
#define TASK(t) (GP(uint8_t *, 0x1018b600) + (t) * 0x74)
#define PLAYER(p) (GP(uint8_t *, 0x1018b604) + (p) * 0x143)

/* the squad's task (+0x1c) and the squad take target `t` */
static void squad_aim(int32_t s, int32_t t)
{
    if (P(int32_t, SQUAD(s), 0x1c) != -1)
        P(int32_t, TASK(P(int32_t, SQUAD(s), 0x1c)), 0x44) = t;
    P(int32_t, SQUAD(s), 0x2c) = t;
}

/* 0x100c21e9: squad `s` attacks target `t`: each of its units (up to the first gone) is
 * sent at it, and the squad's order is 6. `t` */
int32_t __cdecl squad_attack_target(int32_t s, int32_t t)
{
    if (t == -1 || !P(uint32_t, TARGET(t), 0x20))
        return t;
    ai_timing_start();
    int32_t k = P(int32_t, SQUAD(s), 0x24);
    uint32_t unit = P(uint32_t, TARGET(t), 0x20);
    int32_t player = P(int32_t, SQUAD(s), 0x20);
    squad_aim(s, t);
    while (k != -1 && P(uint32_t, TARGET(k), 0x20)) {
        /* (the original tells kind 4 apart, and does the same for both) */
        ai_unit_attack(P(uint32_t, TARGET(k), 0x20), unit);
        k = target_next(player, k);
    }
    P(int32_t, SQUAD(s), 0x14) = 6;
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x101588c0), 0);
    return t;
}

/* 0x100c23c8: squad `s` keeps attacking target `t`: its units that are not under action
 * 0xb, 0x14 or 0x1f are sent at it again; the order is 6. `t` */
int32_t __cdecl squad_attack_on(int32_t s, int32_t t)
{
    if (t == -1 || !P(uint32_t, TARGET(t), 0x20))
        return t;
    ai_timing_start();
    int32_t k = P(int32_t, SQUAD(s), 0x24);
    uint32_t unit = P(uint32_t, TARGET(t), 0x20);
    int32_t player = P(int32_t, SQUAD(s), 0x20);
    squad_aim(s, t);
    while (k != -1) {
        uint8_t *u = P(uint32_t, TARGET(k), 0x20) ? IPA(uint8_t *, ISO_UNITS, P(uint32_t, TARGET(k), 0x20)) : 0;
        if (u && P(uint8_t, u, 0x196) != 0xb && P(uint8_t, u, 0x196) != 0x14 && P(uint8_t, u, 0x196) != 0x1f)
            ai_unit_attack(P(uint32_t, TARGET(k), 0x20), unit);
        k = target_next(player, k);
    }
    P(int32_t, SQUAD(s), 0x14) = 6;
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x101588d4), 0);
    return t;
}

/* 0x100c2765: squad `s`'s units follow target `t`'s unit (all but `t` itself). `s` */
int32_t __cdecl squad_go_to_target(int32_t s, int32_t t)
{
    ai_timing_start();
    int32_t player = P(int32_t, SQUAD(s), 0x20);
    int32_t unit = P(int32_t, TARGET(t), 0x20);
    for (int32_t k = P(int32_t, SQUAD(s), 0x24); k != -1; k = target_next(player, k)) {
        uint32_t u = P(uint32_t, TARGET(k), 0x20);
        if (u && k != t)
            unit_follow(u, unit, 1);
    }
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x10158904), 0);
    return s;
}

/* 0x100c2858: squad `s` retreats: its units (up to the first gone) go to the meeting
 * point, sharing the spot found; +0x128 is cleared and the order is 5. `s` */
int32_t __cdecl squad_retreat(int32_t s)
{
    ai_timing_start();
    int32_t player = P(int32_t, SQUAD(s), 0x20);
    int32_t k = P(int32_t, SQUAD(s), 0x24), spot = -1;
    P(int32_t, SQUAD(s), 0x128) = 0;
    while (k != -1 && P(uint32_t, TARGET(k), 0x20)) {
        spot = unit_go_to_meeting(P(uint32_t, TARGET(k), 0x20), 1, spot);
        k = target_next(player, k);
    }
    P(int32_t, SQUAD(s), 0x14) = 5;
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x1015891c), 0);
    return s;
}

/* 0x100c2a7e: squad `s` is to fight target `t`: the units it wants (+0x8a, by kind) are
 * those the AI would build against `t`'s unit. `s` */
int32_t __cdecl squad_set_target(int32_t s, int32_t t)
{
    int32_t want[16];
    uint32_t unit = P(uint32_t, TARGET(t), 0x20);
    if (!unit)
        return s;
    ai_build_wishes(P(int32_t, SQUAD(s), 0x20), unit, want, 0);
    for (int32_t k = 0; k < 0x10; k++)
        P(int16_t, SQUAD(s), 0x8a + k * 2) = (int16_t)want[k];
    return s;
}

/* 0x100c2b2e: squad `into` takes up to `n` units of kind `kind` from squad `from`. The
 * number taken */
uint32_t __cdecl squad_take_kind(int32_t kind, int32_t from, int32_t into, uint32_t n)
{
    uint32_t got = 0;
    if (!P(int16_t, SQUAD(from), 0x38 + kind * 2))
        return 0;
    for (int32_t k = P(int32_t, SQUAD(from), 0x24); k != -1 && got < n;) {
        int32_t next = target_next(P(int32_t, SQUAD(into), 0x20), k);
        if (P(int32_t, TARGET(k), 0x24) == kind) {
            squad_take(k, into);
            got++;
        }
        k = next;
    }
    return got;
}

/* 0x100c2c0d: whether squad `s` has the units it wants: missing ones are taken from the
 * player's reserve group (+0x135), and what is still missing is asked for (type 6 for kinds
 * 0-5, else 5, with priority `prio`, by the squad's task) */
int32_t __cdecl squad_arrived(int32_t s, uint32_t prio)
{
    int32_t player = P(int32_t, SQUAD(s), 0x20), task = P(int32_t, SQUAD(s), 0x1c), done = 1;
    for (int32_t k = 0; k < 0x10; k++) {
        int32_t need = (int32_t)((uint32_t)P(uint16_t, SQUAD(s), 0x8a + k * 2) - (uint32_t)P(uint16_t, SQUAD(s), 0x38 + k * 2));
        if (need <= 0)
            continue;
        int32_t got = (int32_t)squad_take_kind(k, P(int16_t, PLAYER(player), 0x135), s, (uint32_t)need);
        if (got < need) {
            ai_request_unit(player, k < 6 ? 6 : 5, k, prio, task, 0, 10);
            done = 0;
        }
    }
    return done;
}
