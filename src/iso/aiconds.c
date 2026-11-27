/* The game logic, 0x1006f4d0-0x10070380: helpers of the AI scripts' conditions: comparing
 * with an operator, cached condition values, whether a squad's units are under attack, and
 * the conditions on a player's counts, the difficulty and the clock. */
#include "iso_core.h"
#include "playerinfo.h"
#include "aiconds.h"

#define SQUADS G(uint8_t *, 0x1018b608)
#define TARGETS G(uint8_t *, 0x1018b610)

#define ai_list_first ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x100e2ee5)
#define squad_next ORIG(int32_t(__cdecl *)(int32_t), 0x100c038c)
#define target_next ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x1007223b)
#define squad_of_kind ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x10092060)
#define unit_under_attack ORIG(uint32_t(__cdecl *)(uint32_t), 0x1009e5d8)
#define difficulty ORIG(uint32_t(__cdecl *)(void), 0x100a04f4)
#define ai_condition_transports ORIG(int32_t(__cdecl *)(int32_t, int32_t, uint32_t, int32_t), 0x1006ffa2)
#define AI_PLAYER(p, type, off) P(type, G(uint8_t *, 0x1018b604), (p) * 0x143 + (off))

/* 0x1006f4d0: a OP b, for OP 0 <, 1 <=, 2 >, 3 >=, 4 ==, 5 != (others: false) */
int32_t __cdecl ai_compare(int32_t a, int32_t b, uint32_t op)
{
    switch (op) {
    case 0: return a < b;
    case 1: return a <= b;
    case 2: return a > b;
    case 3: return a >= b;
    case 4: return a == b;
    case 5: return a != b;
    }
    return 0;
}

/* a condition: +4 how it is evaluated (0 always, 1 once, 2 never: the stored value), +8
 * evaluated, +0xc the value, +0x10 its number of arguments (0-4), +0x14 the function */
typedef int32_t(__cdecl *cond_fn)();

/* 0x1006f601: a condition's value for `player` */
int32_t __cdecl ai_condition_value(int32_t player, uint8_t *c, uint32_t a, uint32_t b, uint32_t d, uint32_t e)
{
    cond_fn fn = P(cond_fn, c, 0x14);
    switch (P(int32_t, c, 4)) {
    case 0:
        switch (P(uint32_t, c, 0x10)) {
        case 0: P(int32_t, c, 0xc) = fn(player); break;
        case 1: P(int32_t, c, 0xc) = fn(player, a); break;
        case 2: P(int32_t, c, 0xc) = fn(player, a, b); break;
        case 3: P(int32_t, c, 0xc) = fn(player, a, b, d); break;
        case 4: P(int32_t, c, 0xc) = fn(player, a, b, d, e); break;
        }
        break;
    case 1:
        if (!P(int32_t, c, 8)) {
            P(int32_t, c, 0xc) = fn(player);
            P(int32_t, c, 8) = 1;
        }
        break;
    }
    return P(int32_t, c, 0xc);
}

/* 0x1006f781: evaluates a condition (no arguments) and stores its value */
void __cdecl ai_condition_update(int32_t player, uint8_t *c)
{
    P(int32_t, c, 0xc) = P(cond_fn, c, 0x14)(player);
}

/* 0x1006f7be: a condition that is always true */
int32_t __cdecl ai_condition_true(void) { return 1; }

static int squad_attacked(int32_t player, int32_t squad)
{
    for (int32_t t = P(int32_t, SQUADS, squad * 0x130 + 0x24); t != -1 && P(int32_t, TARGETS, t * 0x120 + 0x20);
         t = target_next(player, t))
        if (unit_under_attack(P(uint32_t, TARGETS, t * 0x120 + 0x20)) & 0xffff)
            return 1;
    return 0;
}

/* 0x1006f7e5: whether a unit of the player's squad of `kind` (-10: of any squad) is under
 * attack */
int32_t __cdecl ai_squad_attacked(int32_t player, int32_t kind)
{
    if (kind == -10) {
        for (int32_t s = ai_list_first(player, 3); s != -1; s = squad_next(s))
            if (squad_attacked(player, s))
                return 1;
        return 0;
    }
    int32_t s = squad_of_kind(player, kind);
    if (s == -1)
        return 0;
    return squad_attacked(player, s);
}

/* 0x1006fd43: the condition "difficulty OP value" */
int32_t __cdecl ai_condition_difficulty(int32_t player, uint32_t op, int32_t value)
{
    (void)player;
    return ai_compare((int32_t)difficulty(), value, op);
}

/* 0x1006fd16: the condition "the part of the map `player` has not seen (percent) OP value";
 * the first argument is not read */
int32_t __cdecl ai_condition_unseen(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare((int32_t)player_unseen(player), value, op);
}

/* 0x1006fd69: the condition "the game clock (iso+0x17dd) OP value" */
int32_t __cdecl ai_condition_clock(int32_t player, uint32_t op, int32_t value)
{
    (void)player;
    return ai_compare(I(int32_t, 0x17dd), value, op);
}

/* 0x1006fe85: the condition "`player`'s materials (+0x1b9b) OP value"; the first argument
 * is not read */
int32_t __cdecl ai_condition_materials(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare(player_count_1b9b(player), value, op);
}

/* The conditions on an AI player's strength (kept by player_targets_add): "count OP value".
 * The first argument is not read */

/* 0x1006fedf: its units of types below 0x14 and 0x18-0x3f (+0xa0) */
int32_t __cdecl ai_condition_units(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare(AI_PLAYER(player, uint16_t, 0xa0), value, op);
}

/* 0x1006ff20: the value of its units of types 0x18-0x3f (+0xa8) */
int32_t __cdecl ai_condition_units_value(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare(AI_PLAYER(player, uint16_t, 0xa8), value, op);
}

/* 0x1006ff61: its other units, not transports (+0xa2) */
int32_t __cdecl ai_condition_others(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare(AI_PLAYER(player, uint16_t, 0xa2), value, op);
}

/* 0x10070024: both counts together (+0xa0 and +0xa2) */
int32_t __cdecl ai_condition_all(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare(AI_PLAYER(player, uint16_t, 0xa0) + AI_PLAYER(player, uint16_t, 0xa2), value, op);
}

/* 0x10070090: its units of target kind `kind` (+0xac); kind 0x22 means the transports
 * (+0xa4, through 0x1006ffa2) */
int32_t __cdecl ai_condition_kind(int32_t self, int32_t player, int32_t kind, uint32_t op, int32_t value)
{
    if (kind == 0x22)
        return ai_condition_transports(self, player, op, value);
    return ai_compare(AI_PLAYER(player, uint16_t, 0xac + kind * 2), value, op);
}

/* 0x1007020d: the units in the player's home squad (+0x135; squad +0x34), 0 without one */
int32_t __cdecl ai_condition_home_units(int32_t player, uint32_t op, int32_t value)
{
    int32_t s = AI_PLAYER(player, int16_t, 0x135);
    return ai_compare(s == -1 ? 0 : P(uint16_t, SQUADS, s * 0x130 + 0x34), value, op);
}

/* 0x10070289: the home squad's units of target kind `kind` (squad +0x38) */
int32_t __cdecl ai_condition_home_kind(int32_t player, int32_t kind, uint32_t op, int32_t value)
{
    int32_t s = AI_PLAYER(player, int16_t, 0x135);
    return ai_compare(s == -1 ? 0 : P(uint16_t, SQUADS, s * 0x130 + 0x38 + kind * 2), value, op);
}
