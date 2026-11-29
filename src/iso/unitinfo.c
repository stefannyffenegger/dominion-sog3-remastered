/* The game logic, 0x1009d9cd-0x1009ff5a: small lookups of a unit's or kind's type values,
 * the names of ranks (0x1013bee8, 0x20 bytes each) and AI values, small unit tests, the AI's
 * wrappers for building, attacking, infecting and moving, and selling a unit. */
#include "iso_core.h"
#include "unitstand.h"
#include "playerstate.h"
#include "playerinfo.h"
#include "buildqueue.h"
#include "buildtick.h"
#include "combat.h"
#include "debugtime.h"
#include "engineexp.h"
#include "sound.h"
#include "spot.h"
#include "unitmove.h"
#include "unitorder.h"
#include "unittarget.h"
#include "weapons.h"
#include "orders2.h"
#include "unitinfo.h"

#define TYPE_TABLE I(uint8_t *, 0x18ec) /* +0 the values, +0x2c values per type */
#define RES_TABLE I(uint8_t *, 0x197c)  /* the same layout, by kind */
#define orig_rand ORIG(int(__cdecl *)(void), 0x100f4d80)

static uint8_t *unit_ptr(uint32_t id) { return I(uint8_t **, ISO_UNITS)[id & 0xffff]; }

/* 0x1009d9cd: kind k's materials cost (economy table value 0) */
int32_t __cdecl kind_cost_materials(uint32_t k)
{
    return P(int32_t *, TYPE_TABLE, 0)[P(int32_t, TYPE_TABLE, 0x2c) * (int32_t)(k & 0xffff)];
}

/* 0x1009da08: the unit's type's first table value (its sight), or 0 */
int32_t __cdecl unit_type_value0(uint32_t unit)
{
    if (!(unit & 0xffff) || !unit_ptr(unit))
        return 0;
    return P(int32_t, P(uint8_t *, TYPE_TABLE, 0), 4 + P(int32_t, unit_ptr(unit), 0xc) * P(int32_t, TYPE_TABLE, 0x2c) * 4);
}

/* 0x1009da9a: kind k's men cost (economy table value 1) */
int32_t __cdecl kind_cost_men(uint32_t k)
{
    return P(int32_t *, TYPE_TABLE, 0)[P(int32_t, TYPE_TABLE, 0x2c) * (int32_t)(k & 0xffff) + 1];
}

/* 0x1009dbc2: one of the unit's type record's values (+0x32): 0 at +0xec, 1 +0xe8, 2 +0xf4,
 * 3 +0xf0; else 0 */
int32_t __cdecl unit_type_field(uint32_t unit, uint8_t which)
{
    if (!(unit & 0xffff) || !unit_ptr(unit))
        return 0;
    uint8_t *t = P(uint8_t *, unit_ptr(unit), 0x32);
    switch (which) {
    case 0: return P(int32_t, t, 0xec);
    case 1: return P(int32_t, t, 0xe8);
    case 2: return P(int32_t, t, 0xf4);
    case 3: return P(int32_t, t, 0xf0);
    default: return 0;
    }
}

/* 0x1009dce7: the unit's type (+0xc), or 0 */
int32_t __cdecl unit_type(uint32_t unit)
{
    if (!(unit & 0xffff) || !unit_ptr(unit))
        return 0;
    return P(int32_t, unit_ptr(unit), 0xc);
}

/* 0x1009dd57: the unit's kind divided by 4 (its race-free kind), or 0 */
int32_t __cdecl unit_kind_quarter(uint32_t unit)
{
    if (!(unit & 0xffff) || !unit_ptr(unit))
        return 0;
    return P(int32_t, unit_ptr(unit), 0x10) / 4;
}

/* 0x1009ddd0: copies the name of unit kind k (by kind / 4); returns `out` */
char *__cdecl unit_type_name(int32_t k, char *out) { return lstrcpyA(out, (const char *)ORIG_PTR(0x1013bee8) + k * 0x20); }

/* The AI's debug names, copied into `out` (the address of each original string by value) */
static char *name_of(uint32_t v, char *out, const uint32_t *names, uint32_t n, uint32_t unknown)
{
    uint32_t a = v < n && names[v] ? names[v] : unknown;
    return lstrcpyA(out, (const char *)ORIG_PTR(a));
}

/* 0x1009de5b: an AI task type's name ("Scan Threats", "Recon", ...) */
char *__cdecl ai_task_type_name(uint32_t v, char *out)
{
    static const uint32_t n[] = {0x101537a8, 0x101537b8, 0x101537c0, 0x10153868, 0x10153890, 0x101538b0,
                                 0x101538d0, 0x101537d0, 0x101537e0, 0x101537e8, 0,          0x101537f0,
                                 0x1015385c, 0x101537fc, 0x1015381c, 0x1015380c, 0x1015382c, 0x10153834,
                                 0x10153840, 0x1015384c, 0x1015390c, 0x101538f8, 0x101538e8};
    return name_of(v, out, n, 0x17, 0x10153920);
}

/* 0x1009e0e3: an AI task state's name ("INITIALIZING", "WAITING", ...) */
char *__cdecl ai_task_state_name(uint32_t v, char *out)
{
    static const uint32_t n[] = {0,          0x10153928, 0x10153938, 0x10153948, 0x10153950, 0x1015395c, 0x10153940,
                                 0x10153968, 0,          0x10153974, 0x10153980, 0x10153988, 0x10153990, 0x10153998};
    return name_of(v, out, n, 0xe, 0x101539a0);
}

/* 0x1009e26a: an AI attitude's name ("Passive", "Defensive", "Offensive", "Aggressive") */
char *__cdecl ai_attitude_name(uint32_t v, char *out)
{
    static const uint32_t n[] = {0x101539a8, 0x101539b0, 0x101539bc, 0x101539c8};
    return name_of(v, out, n, 4, 0x101539d4);
}

/* 0x1009e31a: an AI squad kind's name ("Reserves", "Defense", ...) */
char *__cdecl ai_squad_kind_name(uint32_t v, char *out)
{
    static const uint32_t n[] = {0x101539dc, 0x101539e8, 0x101539f0, 0x101539f8, 0x10153a00, 0x10153a10,
                                 0x10153a20, 0x10153a30, 0x10153a40, 0x10153a48, 0x10153a5c};
    return name_of(v, out, n, 0xb, 0x10153a68);
}

#define can_attack ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t), 0x100d9855)

/* 0x1009e5d8: the unit's attack target (+0x18b) if it can still attack it, else 0 (only the
 * low 16 bits count) */
uint32_t __cdecl unit_valid_target(uint32_t unit)
{
    if (!(unit & 0xffff) || !unit_ptr(unit))
        return 0;
    uint8_t *u = unit_ptr(unit);
    if (!P(uint16_t, u, 0x18b))
        return 0;
    uint32_t r = can_attack(unit, ((uint32_t)(uintptr_t)u & 0xffff0000) | P(uint16_t, u, 0x18b));
    if (!r)
        return 0;
    return (r & 0xffff0000) | P(uint16_t, unit_ptr(unit), 0x18b);
}

/* 0x1009e845: whether the unit is a wall piece (kind 0x88-0x9c) */
int32_t __cdecl unit_is_wall_piece(uint32_t unit)
{
    if (!(unit & 0xffff) || !unit_ptr(unit))
        return 0;
    int32_t k = P(int32_t, unit_ptr(unit), 0x10);
    return k >= 0x88 && k <= 0x9c;
}

/* 0x1009e9a3: whether `player` can build kind*4+side: never kinds 5 and 0x16; with `check`,
 * not when the kind's resource value (+0x20) is negative, except kind 0xf; then the tech
 * tree decides (0x100a37fa) */
int32_t __cdecl can_build(int32_t player, int32_t kind, uint32_t side, int32_t check)
{
    iso_debug_print();
    int32_t v = P(int32_t *, RES_TABLE, 0)[P(int32_t, RES_TABLE, 0x2c) * (kind * 4 + (int32_t)side) + 8];
    if (kind == 5 || kind == 0x16)
        return 0;
    if (check && v < 0 && kind != 0xf)
        return 0;
    int32_t r = tech_allows(player, kind * 4 + (int32_t)side, 1);
    iso_debug_print();
    return r;
}

/* 0x1009ebb9: whether the unit is being built (state '#') */
int32_t __cdecl unit_being_built(uint32_t unit)
{
    if (!(unit & 0xffff) || !unit_ptr(unit))
        return 0;
    return P(uint8_t, unit_ptr(unit), 0x196) == '#';
}

/* 0x1009ed8d: whether the unit is a structure (type 0x40 or above) */
int32_t __cdecl unit_is_structure(uint32_t unit)
{
    if (!(unit & 0xffff) || !unit_ptr(unit))
        return 0;
    return P(int32_t, unit_ptr(unit), 0xc) >= 0x40;
}

/* 0x1009eeb4: whether the unit can't be repaired now: flag 0x100 is set or its level (+0x30)
 * is not 1 (the repair button's test). 0 for no unit */
int32_t __cdecl unit_repair_blocked(uint32_t unit)
{
    if (!(unit & 0xffff) || !unit_ptr(unit))
        return 0;
    uint8_t *u = unit_ptr(unit);
    return (P(uint32_t, u, 0x3e) >> 8 & 1) || P(uint8_t, u, 0x30) != 1;
}

/* 0x1009efda: whether the unit can be given to player `p`'s orders: its mask (+0x2f) has p,
 * it is not busy (+0x3e bit 16) and +0x84 is not 1 */
int32_t __cdecl unit_takes_orders_from(uint32_t unit, uint8_t p)
{
    if (!(unit & 0xffff) || !unit_ptr(unit))
        return 0;
    uint8_t *u = unit_ptr(unit);
    return (1u << (p & 0x1f) & P(uint8_t, u, 0x2f)) && !(P(uint32_t, u, 0x3e) >> 16 & 1) && P(int32_t, u, 0x84) != 1;
}

/* 0x1009f0a3: sets the unit's +0x1b1 */
void __cdecl unit_set_1b1(uint32_t unit, uint16_t v)
{
    if ((unit & 0xffff) && unit_ptr(unit))
        P(uint16_t, unit_ptr(unit), 0x1b1) = v;
}

/* 0x1009f224: starts building kind*4+side for the player (IsoInitBuildStart) */
void __cdecl start_build(int32_t player, int32_t kind, int32_t side)
{
    IsoInitBuildStartC(g_iso, player, (uint32_t)(kind * 4 + side), 0, 0, 0, 0, 0, -1, -1, -1);
}

/* 0x1009f266: cancels the player's build of kind*4+side, by the kind's value +0xcc
 * (IsoCancelBuild) */
void __cdecl cancel_build(int32_t player, int32_t kind, int32_t side)
{
    int32_t v = P(int32_t *, RES_TABLE, 0)[P(int32_t, RES_TABLE, 0x2c) * (kind * 4 + side) + 0x33];
    IsoCancelBuildC(g_iso, v, player);
}

/* 0x1009f6e0: adds a unit through IsoAddUnit (+0x20 0, +0x24 1, the flag 1 if `flag`) */
uint32_t __cdecl unit_place_new(uint32_t player, uint32_t kind, uint32_t a3, int32_t a4, uint32_t a5, uint32_t a6,
                                int32_t flag)
{
    return IsoAddUnitC(g_iso, player, kind, a3, a4, a5, a6, 0, 1, flag != 0);
}

/* 0x1009f71f: the AI sends unit `id` to attack `target`, unless it already has it (+0x17d),
 * is in state 'E' or '&', or can't attack it ("NEW AI TARGET") */
void __cdecl ai_unit_attack(uint32_t id, uint32_t target)
{
    if (!id || !target || target == id)
        return;
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
    if (!u || P(uint16_t, u, 0x17d) == target)
        return;
    if (P(uint8_t, u, 0x147) == 'E' || P(uint8_t, u, 0x147) == '&')
        return;
    if (!unit_can_attack(id, target, 0, 0))
        return;
    DebugStr((const char *)ORIG_PTR(0x10153ac4));
    unit_stop_attack(id);
    unit_attack_target(id, target, 0, 1);
    P(uint16_t, u, 0x193) |= 1;
    if (P(uint8_t, u, 0x195) & 2)
        P(uint8_t, u, 0x195) ^= 2;
}

/* 0x1009f861: sends the unit to where it stands (+0x52, +0x54): stops it */
void __cdecl unit_stop(uint32_t unit)
{
    if ((unit & 0xffff) && unit_ptr(unit))
        unit_move_to(unit & 0xffff, P(int16_t, unit_ptr(unit), 0x52), (uint32_t)(int32_t)P(int16_t, unit_ptr(unit), 0x54), 0);
}

/* 0x1009f8ec: the AI sends engineer `id` (type 0x10-0x13) to infect `target` (type
 * 0x40-0x87), unless it is in state 'E' or '&' ("NEW AI TARGET"): flag 0x1000, the target
 * in +0x17d, action 0x41 */
void __cdecl ai_unit_infect(uint32_t id, uint32_t target)
{
    if (!id || !target || id == target)
        return;
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id], *t = I(uint8_t **, ISO_UNITS)[target];
    if (!t || !u)
        return;
    int32_t tt = P(int32_t, t, 0xc), ut = P(int32_t, u, 0xc);
    if (tt < 0x40 || tt > 0x87 || ut < 0x10 || ut > 0x13)
        return;
    if (P(uint8_t, u, 0x147) == 'E' || P(uint8_t, u, 0x147) == '&')
        return;
    DebugStr((const char *)ORIG_PTR(0x10153ad4));
    P(uint32_t, u, 0x3e) |= 0x1000;
    P(uint16_t, u, 0x17d) = (uint16_t)target;
    P(uint16_t, u, 0x193) |= 1;
    P(int32_t, u, 0xc2) = 0;
    unit_set_action(id, 0x41, 1, 0);
    if (P(uint8_t, u, 0x195) & 2)
        P(uint8_t, u, 0x195) ^= 2;
}

/* 0x1009fa73: the AI moves a unit to (x, y) as member `k` of `n`: it keeps the point in
 * +0x74, takes a spot of the formation (how 3 for a lone first member, 0 for the first, 1
 * for the others) and moves there with a random spread 0-4; after the last member the
 * formation is reset */
void __cdecl unit_move_ai(uint32_t unit, int32_t x, int32_t y, int32_t n, int32_t k)
{
    if (!(unit & 0xffff) || !unit_ptr(unit))
        return;
    P(int16_t, unit_ptr(unit), 0x74) = (int16_t)x;
    P(int16_t, unit_ptr(unit), 0x76) = (int16_t)y;
    int32_t cell;
    uint32_t how = (k & 0xffff) == 1 ? (n == 1 ? 3 : 0) : 1;
    formation_spot(unit, how, n, 0, &x, &y, &cell, 0, 0);
    int16_t spread = (int16_t)(orig_rand() % 5);
    P(uint32_t, unit_ptr(unit), 0x10e) &= 0xfffffffb;
    P(uint32_t, unit_ptr(unit), 0x10e) &= 0xfdffffff;
    /* the original passes the spread with stale upper bits; only the low 16 are used */
    unit_move_order(unit, (int16_t)x, (int16_t)y, 2, (uint16_t)spread, 0, (uint32_t)n, 0, 0, 0);
    if (n > 1 && (k & 0xffff) == n)
        formation_spot(0, 2, 0, 0, 0, 0, 0, 0, 0);
}

/* 0x1009fc30: gives the unit action 0x28 (on) or 0x1e (off) */
void __cdecl unit_action_on_off(uint32_t id, int32_t on)
{
    if (!id || !I(uint8_t **, ISO_UNITS)[id])
        return;
    unit_set_action(id, on ? 0x28 : 0x1e, 1, 0);
}

/* 0x1009ff5a: IsoSellUnit. Not while the unit is in state 0x14 or 'O' (+0x147 or +0x148),
 * nor 'L', ' ' or '!' (the last tested twice on +0x147, never on +0x148). A wall piece not
 * in state 0x14 is wrecked and emptied; another structure gets flag 0x100000 and the next
 * state 0x14, with the selling voice for the local player. 1 if sold */
uint32_t __stdcall IsoSellUnit(uint8_t *iso, uint32_t id)
{
    if (!id || !I(uint8_t **, ISO_UNITS)[id])
        return 0;
    g_iso = iso;
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
    if (!u || P(uint8_t, u, 0x147) == 0x14 || P(uint8_t, u, 0x148) == 0x14 || P(uint8_t, u, 0x147) == 'O' ||
        P(uint8_t, u, 0x148) == 'O')
        return 0;
    uint8_t a = P(uint8_t, u, 0x147), b = P(uint8_t, u, 0x148);
    if (a == 'L' || a == ' ' || a == '!' || b == 'L' || b == ' ' || a == '!')
        return 0;
    if (!unit_is_structure(id))
        return 0;
    if (unit_is_wall_piece(id)) {
        if (P(uint8_t, u, 0x196) == 0x14)
            return 0;
        bridge_link(id, 1);
        occupant_eject((int)id);
        iso_debug_print();
        return 1;
    }
    iso_debug_print();
    P(uint32_t, u, 0x10e) |= 0x100000;
    P(uint8_t, u, 0x148) = 0x14;
    if (P(uint8_t, u, 0x14) == I(uint32_t, ISO_LOCAL_PLAYER))
        unit_voice(u, 8, 0, 0);
    return 1;
}
