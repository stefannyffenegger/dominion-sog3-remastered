/* The game logic, 0x1004d8a6-0x1004e212: which of a computer player's squads to send, and
 * the target near one of its own units (squads: 0x130-byte records at G(0x1018b608),
 * targets: 0x120-byte records at G(0x1018b610), +0x20 the unit, +0x24 its kind, +0x90 per
 * player the squad on it). */
#include "iso_core.h"
#include "unitkeep.h"
#include "squadpick.h"
#include "aisquads.h"
#include "unitinfo.h"
#include "targets.h"
#include "squadorders.h"

#define ai_list_first ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x100e2ee5)
#define squad_next ORIG(int32_t(__cdecl *)(int32_t), 0x100c038c)
#define target_next ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x1007223b)

#define SQUAD(i, off) P(int32_t, G(uint8_t *, 0x1018b608), (i) * 0x130 + (off))
#define TARGET(i, off) P(int32_t, G(uint8_t *, 0x1018b610), (i) * 0x120 + (off))
#define AI_PLAYER(p, type, off) P(type, G(uint8_t *, 0x1018b604), (p) * 0x143 + (off))
#define SECTOR(s) (I(uint8_t *, 0xc2eb) + (s) * 0x1e)
#define KIND_BASE 0x14


/* 0x1004df45: the unit in sector `sector` (its list from +2) of another player than
 * `player` that `player` may order about (`unit_takes_orders_from`) with the highest
 * value above 1 (`unit_tile_value`), or -1 */
int32_t __cdecl sector_best_enemy(int32_t sector, uint32_t player)
{
    if (sector == -1)
        return -1;
    int32_t best = -1;
    uint32_t most = 1;
    uint16_t id = P(uint16_t, SECTOR(sector), 2);
    uint8_t *u;
    while (id && (u = I(uint8_t **, ISO_UNITS)[id])) {
        uint32_t v;
        if (P(uint8_t, u, 0x14) != player && unit_takes_orders_from(id, (uint8_t)player) &&
            most < (v = (uint32_t)unit_tile_value(id))) {
            best = id;
            most = v;
        }
        id = P(uint16_t, u, 0x393);
    }
    return best;
}

/* 0x1004db61: a target for squad `s` from its player's list (from its +0x24, by
 * `target_field70`): with `want` -2 the first usable one, -1 the one of highest unit value,
 * 0 the one highest in the player's kind field (+0xd of its AI record), else the first of
 * kind `want`; usable means its unit takes orders from the player. Squad `squad` is set on
 * it (`squad_set_target`) when it has a unit. The target (the squad's own +0x24 when
 * nothing better is found) */
int32_t __cdecl target_pick(int32_t s, int32_t want, int32_t squad)
{
    int32_t best = SQUAD(s, 0x24), t = best, player = SQUAD(s, 0x20);
    uint8_t field = AI_PLAYER(player, uint8_t, 0xd);
    uint32_t most = 0;
    int found = 0;
    while (!found && t != -1 && TARGET(t, 0x20)) {
        uint16_t unit = (uint16_t)TARGET(t, 0x20);
        if (unit_takes_orders_from(unit, (uint8_t)player)) {
            if (want == -2) {
                found = 1;
            } else if (want == -1) {
                uint32_t v = (uint32_t)unit_tile_value(unit);
                if (most < v) {
                    best = t;
                    most = v;
                }
            } else if (want == 0) {
                uint32_t v = (uint32_t)unit_type_field(unit, field);
                if (most < v) {
                    best = t;
                    most = v;
                }
            } else if (TARGET(t, 0x24) == want) {
                best = t;
                found = 1;
            }
        }
        t = target_field70(player, t);
    }
    if (best != -1 && TARGET(best, 0x20))
        squad_set_target(squad, best);
    return best;
}
/* the player's first target of kind 0x14, from the first target of its squad +0x123 on */
static int32_t base_target(uint32_t player)
{
    int32_t sq = AI_PLAYER(player, int16_t, 0x123);
    int32_t t = sq == -1 ? -1 : SQUAD(sq, 0x24);
    while (t != -1 && TARGET(t, 0x24) != KIND_BASE)
        t = target_next((int32_t)player, t);
    return t;
}

/* the squad of list `list` with the largest value (+0x120, ties to the later), among those
 * with no task (+0x1c) unless `any`; `best` carries over */
static int32_t largest_squad(uint32_t player, int32_t list, int32_t any, int32_t *best, int32_t r)
{
    for (int32_t s = ai_list_first((int32_t)player, list); s != -1; s = squad_next(s))
        if ((any || SQUAD(s, 0x1c) == -1) && SQUAD(s, 0x120) >= *best) {
            *best = SQUAD(s, 0x120);
            r = s;
        }
    return r;
}

/* 0x1004d8a6: the squad to send: the one on an enemy target within 1000 of the player's
 * base target (type 0x17), its +0x2c set to that target; otherwise the largest of list 4,
 * and with `reserve` of list 5 too (then its +0x2c cleared to -1) */
int32_t __cdecl squad_pick_attack(uint32_t player, int32_t reserve, int32_t any)
{
    int32_t best = 0, r = -1;
    int32_t base = base_target(player);
    int32_t found = base == -1 ? -1 : target_find(base, player, 1000, 0, 0x17, 0, 0);
    if (found != -1) {
        r = P(int32_t, G(uint8_t *, 0x1018b610), found * 0x120 + (int32_t)player * 4 + 0x90);
        if (r != -1)
            SQUAD(r, 0x2c) = found;
        return r;
    }
    r = largest_squad(player, 4, any, &best, r);
    if (!reserve)
        return r;
    r = largest_squad(player, 5, any, &best, r);
    if (r != -1)
        SQUAD(r, 0x2c) = -1;
    return r;
}

/* 0x1004dd72: a squad with units of `type`: the one on an enemy target of that type within
 * 1000 of the player's base target; otherwise the first of list 5 (types 0x10-0x27, as the
 * test is written) or list 4 that has some (+0x38 per type). Its +0x2c gets the target
 * found, or -1 */
int32_t __cdecl squad_pick_with(uint32_t player, uint32_t type)
{
    int32_t base = base_target(player), r;
    int32_t found = base == -1 ? -1 : target_find(base, player, 1000, -2, (int32_t)type, 0, 0);
    if (found != -1) {
        r = P(int32_t, G(uint8_t *, 0x1018b610), found * 0x120 + (int32_t)player * 4 + 0x90);
    } else {
        int32_t list = ((type & 0x3fffffff) >= 0x10 && (type << 2) <= 0x9f) ? 5 : 4;
        r = ai_list_first((int32_t)player, list);
        while (r != -1 && !P(uint16_t, G(uint8_t *, 0x1018b608), r * 0x130 + (int32_t)type * 2 + 0x38))
            r = squad_next(r);
    }
    if (r != -1)
        SQUAD(r, 0x2c) = found;
    return r;
}

/* sector `s` has units of a player other than `player` (+0x18, +0x19) */
static int others_there(uint8_t *s, uint8_t others)
{
    return (others & P(uint8_t, s, 0x19)) || (others & P(uint8_t, s, 0x18));
}

/* 0x1004e052: the enemy unit of the most tile value in the unit's sector or its eight
 * neighbours (`sector_best_enemy` per sector). A neighbour where none is found still compares the
 * value found before it, and can make the answer -1 (kept). -1 when nothing above 0 */
int32_t __cdecl sector_enemy_near(int32_t id, uint32_t player)
{
    int32_t best = -1;
    uint32_t best_value = 1, value = 0;
    int32_t sector = P(int16_t, iso_unit(id), 0x1a1);
    if (sector == -1)
        return -1;
    uint8_t *s = SECTOR(sector);
    uint8_t others = (uint8_t)~(1u << (player & 0x1f));
    if (others_there(s, others) && (best = sector_best_enemy(sector, player)) != -1)
        best_value = (uint32_t)unit_tile_value((uint16_t)best);
    for (int i = 0; i < 8; i++) {
        int32_t n = P(int16_t, s, 6 + i * 2);
        if (n < 0 || !others_there(SECTOR(n), others))
            continue;
        int32_t e = sector_best_enemy(n, player);
        if (e != -1)
            value = (uint32_t)unit_tile_value((uint16_t)e);
        if (best_value < value) {
            best_value = value;
            best = e;
        }
    }
    return best <= 0 ? -1 : best;
}

/* 0x1004e212: a target near target `t`'s unit for the player: through unit_find_threat within
 * `range` (times 64). Mode 0 asks for the type's value (+0xec), mode -1 for its weapon's
 * (+0x20, +0x38); both then drop the type. The unit found gives its target (+0x1b1);
 * when none is found, the best enemy unit nearby (a unit id, where callers expect a
 * target; kept) */
int32_t __cdecl target_find(int32_t t, uint32_t player, int32_t range, int32_t mode, int32_t type, int32_t a,
                            int32_t b)
{
    int32_t unit = TARGET(t, 0x20), value = 0;
    uint8_t *types = I(uint8_t *, 0x197c);
    uint8_t *rec = *(uint8_t **)types + P(int32_t, types, 0x2c) * type * 0x10;
    if (mode == 0) {
        value = P(int32_t, rec, 0xec);
        type = -1;
    }
    if (mode == -1 && rec && P(uint8_t *, rec, 0x20)) {
        value = P(int32_t, P(uint8_t *, rec, 0x20), 0x38);
        type = -1;
    }
    uint16_t found = unit_find_threat((uint16_t)unit, player, range << 6, mode, value, type, a, b);
    if (found)
        return P(int16_t, iso_unit(found), 0x1b1);
    return sector_enemy_near(unit, player);
}
