/* The game logic, 0x10094d90-0x10095d80: the players' numbered groups (a unit's group at
 * +0x15, the members of group k of player p at 0x1017c8a0 + p*0x28 + k*4) and a group's
 * attack order. */
#include "iso_core.h"
#include "unitsettarget.h"
#include "unitorder.h"
#include "orders2.h"
#include "spot.h"
#include "unitmove.h"
#include "rendezvous.h"
#include "groups.h"

#define GROUPS(p, k) G(int32_t, 0x1017c8a0 + (p) * 0x28 + (k) * 4)
#define can_attack_with ORIG(int(__cdecl *)(uint32_t, uint32_t), 0x100d9855)
#define unit_order ORIG(void(__cdecl *)(uint32_t, int, int, int), 0x1009cc91)
#define unit_send_to_kt ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int, int), 0x100a1196)
#define LEADER(p, g) G(uint32_t, 0x1017c89c + (g) * 4 + (p) * 0x28)

static uint8_t *unit_ptr(int32_t id) { return I(uint8_t **, ISO_UNITS)[id]; }

/* 0x10094d90: allocates `n` records of 0x26 bytes (0x1017c888). Nonzero if it could */
int32_t __cdecl records_1017c888_alloc(int32_t n)
{
    G(int32_t, 0x1017c898) = n;
    G(int32_t, 0x1017c894) = n * 0x26;
    G(void *, 0x1017c888) = winmalloc((SIZE_T)G(int32_t, 0x1017c894), 1);
    return G(void *, 0x1017c888) != 0;
}

/* 0x10094de5, 0x10094e1f: the group records read from / written to a saved game's file.
 * Not reached by a test. */
int32_t __cdecl groups_read(void *f) { return mmioRead((HMMIO)f, G(char *, 0x1017c888), G(int32_t, 0x1017c894)) > 0; }
int32_t __cdecl groups_write(void *f) { return mmioWrite((HMMIO)f, G(char *, 0x1017c888), G(int32_t, 0x1017c894)) != 0; }

/* 0x10094e59: the group records freed (the pointer kept, as the original). Not reached by
 * a test. */
void __cdecl groups_free(void)
{
    if (G(void *, 0x1017c888))
        winfree(G(void *, 0x1017c888));
}

/* 0x100950c0: the entry of the unit's group (1-9) in its player's table at 0x1017c89c */
uint32_t __cdecl unit_group_entry(int32_t unit)
{
    uint8_t *u = unit_ptr(unit);
    if (u) {
        uint32_t g = P(uint8_t, u, 0x15);
        if (g && g < 10)
            return G(uint32_t, 0x1017c89c + g * 4 + P(uint8_t, u, 0x14) * 0x28);
    }
    return 0;
}

/* 0x1009528d: takes the unit out of its player's group slots */
void __cdecl unit_groups_drop(int32_t unit)
{
    uint32_t p = P(uint8_t, unit_ptr(unit), 0x14);
    for (int k = 0; k < 10; k++)
        if (GROUPS(p, k) == unit)
            GROUPS(p, k) = 0;
}

/* 0x1009530a: for a unit of kind 0xc, its slot (1-10) in its player's groups, or 0 */
int32_t __cdecl unit_group_slot(int32_t unit)
{
    uint8_t *u = unit_ptr(unit);
    if (!u || P(int32_t, u, 0x10) != 0xc)
        return 0;
    for (int k = 0; k < 10; k++)
        if (GROUPS(P(uint8_t, unit_ptr(unit), 0x14), k) == unit)
            return k + 1;
    return 0;
}

/* 0x10095c3b: the members of `u`'s group (same player, kind 0-7, not flagged +0x10e bits
 * 23, 17 or 3) that can attack `target` are ordered to (order 7) */
void __cdecl group_attack(uint8_t *u, uint32_t target)
{
    uint32_t group = P(uint8_t, u, 0x15);
    if ((int32_t)group <= 0)
        return;
    uint32_t player = P(uint8_t, u, 0x14);
    for (int32_t k = 0; k < I(int32_t, ISO_UNIT_COUNT); k++) {
        uint32_t id = I(uint32_t *, ISO_UNIT_LIST)[k];
        uint8_t *m = unit_ptr((int32_t)id);
        if (!m || P(uint8_t, m, 0x15) != group || P(uint8_t, m, 0x14) != player || P(int32_t, m, 0x10) < 0 ||
            P(int32_t, m, 0x10) > 7 || !target || (P(uint32_t, m, 0x10e) >> 23 & 1) || (P(uint32_t, m, 0x10e) >> 17 & 1) ||
            (P(uint32_t, m, 0x10e) >> 3 & 1))
            continue;
        if (can_attack_with(target, id))
            unit_order(id, 7, 1, 0);
    }
}

/* 0x1009514b: the leader of the local player's group g (1-9), 0 for none */
uint32_t __cdecl group_leader(uint32_t g)
{
    if (!g || g > 9)
        return 0;
    return LEADER(I(int32_t, ISO_LOCAL_PLAYER), g);
}

/* 0x1009519a: the unit becomes the leader of its player's group g; the group follows it */
void __cdecl group_set_leader(uint32_t g, uint32_t unit)
{
    uint8_t *u = unit_ptr((int32_t)unit);
    if (u && g && g < 10)
        LEADER(P(uint8_t, u, U_PLAYER), g) = unit;
    group_follow(unit);
}

/* 0x10095214: the local player's group g loses its leader; another member takes over */
void __cdecl group_clear_leader(uint32_t g)
{
    if (g && g < 10) {
        uint32_t old = LEADER(I(int32_t, ISO_LOCAL_PLAYER), g);
        LEADER(I(int32_t, ISO_LOCAL_PLAYER), g) = 0;
        group_new_leader(g, old);
    }
}

/* 0x100953b5: a new leader for the local player's group g: the first member (other than
 * `old`) of unit class 0xc-0xf; its id, 0 for none */
uint32_t __cdecl group_new_leader(uint32_t g, uint32_t old)
{
    for (int32_t k = 0; k < I(int32_t, ISO_UNIT_COUNT); k++) {
        uint32_t id = I(uint32_t *, ISO_UNIT_LIST)[k];
        uint8_t *u = unit_ptr((int32_t)id);
        if (u && P(uint8_t, u, U_PLAYER) == I(uint32_t, ISO_LOCAL_PLAYER) && id != old && P(uint8_t, u, U_GROUP) == g &&
            P(int32_t, u, U_CLASS) > 0xb && P(int32_t, u, U_CLASS) < 0x10) {
            group_set_leader(g, id);
            return id;
        }
    }
    return 0;
}

/* 0x100955bf: the other members of the leader's group (ground units, not aircraft) drop
 * their targets and follow it */
void __cdecl group_follow(uint32_t leader)
{
    uint32_t g = (uint32_t)unit_group_slot((int32_t)leader);
    uint8_t *l = unit_ptr((int32_t)leader);
    if (!g || !l)
        return;
    for (int32_t k = 0; k < I(int32_t, ISO_UNIT_COUNT); k++) {
        uint32_t id = I(uint32_t *, ISO_UNIT_LIST)[k];
        uint8_t *u = unit_ptr((int32_t)id);
        if (u && P(uint8_t, u, U_PLAYER) == P(uint8_t, l, U_PLAYER) && P(uint8_t, u, U_GROUP) == g && id != leader &&
            P(int32_t, u, U_ID_TYPE) < 0x40 && (P(int32_t, u, U_ID_TYPE) < 0x30 || P(int32_t, u, U_ID_TYPE) > 0x37)) {
            unit_set_target(id & 0xffff, 0);
            P(uint8_t, u, 0x195) ^= 2;
            unit_set_action(id, 0x1e, 1, 0);
            unit_set_state(id, 0x1e);
            unit_follow(id, (int32_t)leader, 0);
        }
    }
}

/* the unit's guard partner (+0x9a, both ways) is dropped */
static void drop_partner(uint8_t *u)
{
    if (P(int16_t, u, 0x9a)) {
        P(int16_t, unit_ptr(P(uint16_t, u, 0x9a)), 0x9a) = 0;
        P(int16_t, u, 0x9a) = 0;
    }
}

/* a free spot near (x, y) for the unit (0: none), then a move order there (its result in *moved) */
static int move_near(uint32_t id, int32_t *x, int32_t *y, int32_t *moved)
{
    int32_t cell;
    if (!formation_spot(id, 3, 1, 0, x, y, &cell, 0, 0) && !formation_spot(id, 3, 1, 0, x, y, &cell, 1, 0))
        return 0;
    *moved = unit_move_order(id, (int16_t)*x, (int16_t)*y, 2, 0, 0, 1, 0, 0, 1);
    return 1;
}

/* 0x100958a8: sends the unit back: to the first of its player's units with flag 0x100000 (by
 * id; it then waits there, +0x1ab), else to the player's rally point (+0x2dab, when set),
 * else with `fallback` to the nearest held key target. 1 if sent (or the move failed at the
 * first), 0 if not */
int32_t __cdecl unit_send_back(uint32_t id, int32_t fallback)
{
    uint32_t i = id & 0xffff;
    uint8_t *u;
    if (!i || i >= 2000 || !(u = unit_ptr((int32_t)i)))
        return 0;
    uint32_t player = P(uint8_t, u, U_PLAYER);
    for (int32_t k = 1; k < 2000; k++) {
        uint8_t *b = unit_ptr(k);
        if (!b || P(uint8_t, b, U_PLAYER) != player || !(P(uint32_t, b, U_FLAGS) >> 0x14 & 1))
            continue;
        int32_t x = P(int16_t, b, U_X), y = P(int16_t, b, U_Y);
        int32_t moved;
        if (!move_near(id, &x, &y, &moved))
            return 0;
        if (moved) {
            drop_partner(u);
            P(int16_t, u, 0x1ab) = (int16_t)k;
            P(uint16_t, u, 0x193) &= 0xfff7;
            unit_set_action(id, 0x1f, 1, 0);
            P(uint16_t, u, 0x193) |= 4;
        }
        return 1;
    }
    if (I(int32_t, player * 0x1461 + 0x2db3) == 1) {
        int32_t x = I(int32_t, player * 0x1461 + 0x2dab), y = I(int32_t, player * 0x1461 + 0x2daf);
        int32_t moved;
        if (!move_near(id, &x, &y, &moved))
            return 0;
        if (moved) {
            drop_partner(u);
            unit_set_state(id, 0x1e);
            unit_set_action(id, 0x1e, 1, 0);
            return 1;
        }
    }
    if (fallback) {
        int32_t kt = kt_nearest_held((uint16_t)id, 1);
        if (kt >= 0) {
            unit_send_to_kt(id, (uint32_t)kt, 0, 0, 1);
            return 1;
        }
    }
    return 0;
}

/* 0x10095711: a commander (types 0xc-0xf) switches its thumper (+0x3e bit 20): on, the
 * player's other units lose theirs. Not reached by a test. */
void __cdecl commander_thumper_toggle(uint32_t id)
{
    uint8_t *u;
    if (!id || id >= 2000 || !(u = I(uint8_t **, ISO_UNITS)[id]) || P(int32_t, u, 0xc) < 0xc || P(int32_t, u, 0xc) > 0xf)
        return;
    if (P(uint32_t, u, 0x3e) >> 20 & 1) {
        P(uint32_t, u, 0x3e) &= ~0x100000u;
        return;
    }
    uint8_t player = P(uint8_t, u, 0x14);
    for (int i = 1; i < 2000; i++) {
        uint8_t *o = I(uint8_t **, ISO_UNITS)[i];
        if (o && P(uint8_t, o, 0x14) == player)
            P(uint32_t, o, 0x3e) &= ~0x100000u;
    }
    P(uint32_t, u, 0x3e) |= 0x100000;
}

/* 0x10095809 (exported): every selected unit of `player` switches its thumper; 0 without
 * a selection. Not reached by a test. */
int32_t __stdcall IsoToggleCommanderThumperC(uint8_t *iso, uint32_t player)
{
    g_iso = iso;
    if (player >= 8 || I(int32_t, 0x1b23 + player * 4) < 1)
        return 0;
    uint32_t n = I(uint32_t, 0x1b23 + player * 4);
    for (uint32_t i = 0; i < n; i++)
        commander_thumper_toggle(I(uint16_t *, 0x193c + player * 4)[i]);
    return 1;
}
