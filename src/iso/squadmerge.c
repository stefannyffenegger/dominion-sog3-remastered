/* The game logic, 0x100c179d-0x100c21d4: the computer player moving units between squads,
 * merging squads, letting a squad go, and making one strong enough (squads: 0x130-byte
 * records at G(0x1018b608): +0 in use, +0xc the list it is on, +0x1c, +0x20 the player,
 * +0x24/+0x28 its first and last unit, +0x30 and +0xdc squads it refers to, +0x34 its unit
 * count, +0x114/+0x118/+0x120 its totals). */
#include "iso_core.h"
#include "squadtarget.h"
#include "aisquads.h"
#include "targets.h"
#include "squadlist.h"
#include "aiactivate.h"
#include "ailists.h"
#include "aitasks.h"
#include "aigroup.h"
#include "squadmerge.h"

#define SQUAD(k) (GP(uint8_t *, 0x1018b608) + (k) * 0x130)
#define TASK(t) (GP(uint8_t *, 0x1018b600) + (t) * 0x74)
#define PLAYER(p) (GP(uint8_t *, 0x1018b604) + (p) * 0x143)

/* 0x100c179d: unit (target) `t` joins squad `s`; from an attacking squad (lists 4 and 5)
 * it is first dropped from the player's targets, otherwise from its old squad. `s` */
int32_t __cdecl squad_take(int32_t t, int32_t s)
{
    if (t == -1 || s == -1)
        return s;
    if (P(int32_t, SQUAD(s), 0xc) == 4 || P(int32_t, SQUAD(s), 0xc) == 5) {
        squad_drop_target(P(int32_t, SQUAD(s), 0x20), t);
        squad_add_unit(s, t);
    } else {
        squad_remove_target(t);
        squad_add_unit(s, t);
    }
    return s;
}

/* 0x100c1858: squad `from`'s units all join squad `into`; `from` is left empty and, with
 * `release`, let go. `into` */
int32_t __cdecl squad_merge(int32_t into, int32_t from, int32_t release)
{
    int32_t player = P(int32_t, SQUAD(into), 0x20);
    for (int32_t t = P(int32_t, SQUAD(from), 0x24); t != -1;) {
        int32_t next = target_next(player, t);
        squad_take(t, into);
        t = next;
    }
    P(int32_t, SQUAD(from), 0x24) = -1;
    P(int32_t, SQUAD(from), 0x28) = -1;
    P(int16_t, SQUAD(from), 0x34) = 0;
    if (release)
        squad_idle(from);
    return into;
}

/* 0x100c197b: lets squad `s` go: every reference to it is cleared (its player's tasks of
 * list 7, +0x38 and +0x40; squads of list 2, +0x30 and +0xdc; the player's record +0x125,
 * whose group is taken back, +0x127, +0x129, +0x12d, +0x131), it is taken off its list and
 * put first on the free list. The loop over the 8 players only checks that each is active
 * and then clears the squad's own player each time. The list's last squad */
int32_t __cdecl squad_idle(int32_t s)
{
    if (s == -1)
        return -1;
    int32_t player = P(int32_t, SQUAD(s), 0x20), list = P(int32_t, SQUAD(s), 0xc);
    int32_t prev = squad_prev(s), next = squad_next(s), free = squad_first();
    for (uint32_t k = 0; k < 8; k++) {
        if (!ai_player_active((int32_t)k))
            continue;
        for (int32_t t = ai_list_first(player, 7); t != -1; t = task_next(t)) {
            if (P(int32_t, TASK(t), 0x38) == s)
                P(int32_t, TASK(t), 0x38) = -1;
            if (P(int32_t, TASK(t), 0x40) == s)
                P(int32_t, TASK(t), 0x40) = -1;
        }
        for (int32_t q = ai_list_first(player, 2); q != -1; q = squad_next(q)) {
            if (P(int32_t, SQUAD(q), 0x30) == s)
                P(int32_t, SQUAD(q), 0x30) = -1;
            if (P(int32_t, SQUAD(q), 0xdc) == s)
                P(int32_t, SQUAD(q), 0xdc) = -1;
        }
        if (P(int16_t, PLAYER(player), 0x125) == s)
            ai_group_take(player, P(int16_t, PLAYER(player), 0x135));
        if (P(int32_t, PLAYER(player), 0x129) == s)
            P(int32_t, PLAYER(player), 0x129) = -1;
        if (P(int16_t, PLAYER(player), 0x127) == s)
            P(int16_t, PLAYER(player), 0x127) = (int16_t)P(int32_t, PLAYER(player), 0x129);
        if (P(int32_t, PLAYER(player), 0x12d) == s)
            P(int32_t, PLAYER(player), 0x12d) = -1;
        if (P(int32_t, PLAYER(player), 0x131) == s)
            P(int32_t, PLAYER(player), 0x131) = -1;
    }
    if (prev != -1) {
        squad_set_next(prev, next);
        if (next != -1)
            squad_set_prev(next, prev);
        else
            ai_list_set_last(player, list, prev);
    } else {
        ai_list_set_first(player, list, next);
        if (next != -1)
            squad_set_prev(next, prev);
        else
            ai_list_set_last(player, list, -1);
    }
    if (free != -1) {
        squad_set_next(s, free);
        squad_set_prev(free, -1);
        squad_set_prev(s, -1);
    } else {
        squad_set_next(s, -1);
        squad_set_prev(s, -1);
    }
    P(int32_t, SQUAD(s), 0) = 0;
    squad_set_first(s);
    P(int32_t, SQUAD(s), 0x1c) = -1;
    return ai_list_last(player, list);
}

/* 0x100c1e64: squad `s` takes units from squad `from` (its first that is not of kind 4)
 * until its total +0x118 reaches `strength` or, with `strength` 0, its total +0x114 reaches
 * `health`, or `from` runs out. Whether it got there */
int32_t __cdecl squad_fill(int32_t from, int32_t s, uint32_t strength, uint32_t health)
{
    uint32_t want = strength ? strength : health;
    uint32_t have = P(uint32_t, SQUAD(s), strength ? 0x118 : 0x114);
    int32_t player = P(int32_t, SQUAD(from), 0x20);
    while (P(uint16_t, SQUAD(from), 0x34) && have < want) {
        int32_t t = P(int32_t, SQUAD(from), 0x24);
        while (t != -1 && P(int32_t, GP(uint8_t *, 0x1018b610) + t * 0x120, 0x24) == 4)
            t = target_next(player, t);
        if (t == -1)
            break;
        squad_take(t, s);
        have = P(uint32_t, SQUAD(s), strength ? 0x118 : 0x114);
    }
    return want <= have;
}

/* 0x100c200a: whether squad `s` is strong enough against the squad it is to fight
 * (+0x30), topping it up from its player's reserve group (+0x135) when it is not: on list
 * 2 to twice that squad's +0x114 when its +0x120 is the smaller, on list 7 when its +0x118
 * is below that squad's +0x114 */
int32_t __cdecl squad_ready(int32_t s)
{
    int32_t foe = P(int32_t, SQUAD(s), 0x30);
    int32_t group = P(int16_t, PLAYER(P(int32_t, SQUAD(s), 0x20)), 0x135);
    if (foe == -1)
        return 0;
    switch (P(int32_t, SQUAD(s), 0x10)) {
    case 2:
        if (P(int32_t, SQUAD(s), 0x120) < P(int32_t, SQUAD(foe), 0x120))
            return squad_fill(group, s, 0, (uint32_t)(int32_t)(int64_t)((double)P(int32_t, SQUAD(foe), 0x114) * 2.0));
        return 1;
    case 7:
        if (P(int32_t, SQUAD(s), 0x118) < P(int32_t, SQUAD(foe), 0x114))
            return squad_fill(group, s, (uint32_t)(int32_t)(int64_t)((double)P(int32_t, SQUAD(foe), 0x114) * 2.0), 0);
        return 0;
    }
    return 0;
}
