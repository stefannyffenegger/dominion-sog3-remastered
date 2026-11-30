/* The game logic, 0x1006f4d0-0x10070380 (and 0x1009d69e): helpers of the AI scripts' conditions: comparing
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

/* 0x1006f7d3, 0x1006fd04: conditions that are never true */
int32_t __cdecl ai_condition_false(void) { return 0; }
int32_t __cdecl ai_condition_false2(void) { return 0; }

/* the base threat flags (+0xe0, +0xe4, +0xe8, +0xec, set by `base_threat`) of the player's
 * home squad (+0x123), or (`kind` -10) whether any of its squads (list 3) has it */
static int32_t squad_flag(int32_t player, int32_t kind, int32_t off)
{
    if (kind == -10) {
        for (int32_t s = ai_list_first(player, 3); s != -1; s = squad_next(s))
            if (P(int32_t, SQUADS, s * 0x130 + off))
                return 1;
        return 0;
    }
    return P(int32_t, SQUADS, AI_PLAYER(player, int16_t, 0x123) * 0x130 + off);
}

/* 0x1006f96c, 0x1006fa52, 0x1006fb38, 0x1006fc1e: the four flags */
int32_t __cdecl ai_squad_flag_e0(int32_t player, int32_t kind) { return squad_flag(player, kind, 0xe0); }
int32_t __cdecl ai_squad_flag_e4(int32_t player, int32_t kind) { return squad_flag(player, kind, 0xe4); }
int32_t __cdecl ai_squad_flag_e8(int32_t player, int32_t kind) { return squad_flag(player, kind, 0xe8); }
int32_t __cdecl ai_squad_flag_ec(int32_t player, int32_t kind) { return squad_flag(player, kind, 0xec); }

/* 0x1009d69e: whether `player`'s bit is set in event `event`'s byte +0x19 (+0xc2eb, 0x1e
 * bytes each) */
uint32_t __cdecl event_player_bit(int32_t event, uint8_t player)
{
    return P(uint8_t, I(uint8_t *, 0xc2eb), 0x19 + event * 0x1e) & (1u << (player & 0x1f));
}

/* 0x1006fd8f: the condition "event `event` has the player's bit" */
int32_t __cdecl ai_condition_event(int32_t self, uint8_t player, int32_t event)
{
    (void)self;
    return (int32_t)event_player_bit(event, player);
}

/* 0x1006fdaf: the condition "the player's +0x6a OP value" */
int32_t __cdecl ai_condition_6a(int32_t player, uint32_t op, int32_t value)
{
    return ai_compare(AI_PLAYER(player, int32_t, 0x6a), value, op);
}

/* 0x1006fdf3: the condition "the number of `player`'s squads in lists 4 and 5 OP value" */
int32_t __cdecl ai_condition_squads(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    int32_t n = 0;
    for (int32_t s = ai_list_first(player, 4); s != -1; s = squad_next(s))
        n++;
    for (int32_t s = ai_list_first(player, 5); s != -1; s = squad_next(s))
        n++;
    return ai_compare(n, value, op);
}

/* 0x1006feb2: the condition "`player`'s men (+0x1b97) OP value" */
int32_t __cdecl ai_condition_men(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare(player_count_1b97(player), value, op);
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

/* 0x1006ffa2: its transports (+0xa4) */
int32_t __cdecl ai_condition_transports(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare(AI_PLAYER(player, uint16_t, 0xa4), value, op);
}

/* 0x1006ffe3: its +0xaa count */
int32_t __cdecl ai_condition_count_aa(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare(AI_PLAYER(player, uint16_t, 0xaa), value, op);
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

/* 0x1007010c: its +0xa6 and +0xa8 counts together */
int32_t __cdecl ai_condition_count_a6a8(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare(AI_PLAYER(player, uint16_t, 0xa8) + AI_PLAYER(player, uint16_t, 0xa6), value, op);
}

/* 0x10070178: its +0x7a count */
int32_t __cdecl ai_condition_count_7a(int32_t self, int32_t player, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare(AI_PLAYER(player, uint16_t, 0x7a), value, op);
}

/* 0x100701bf: its count `n` of the table at +0x5c */
int32_t __cdecl ai_condition_count_n(int32_t self, int32_t player, int32_t n, uint32_t op, int32_t value)
{
    (void)self;
    return ai_compare(AI_PLAYER(player, uint16_t, 0x5c + n * 2), value, op);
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

/* 0x10070306: the home squad's +0x11c (0 without one) OP value */
int32_t __cdecl ai_condition_home_11c(int32_t player, uint32_t op, int32_t value)
{
    int32_t s = AI_PLAYER(player, int16_t, 0x135);
    return ai_compare(s == -1 ? 0 : P(int32_t, SQUADS, s * 0x130 + 0x11c), value, op);
}
