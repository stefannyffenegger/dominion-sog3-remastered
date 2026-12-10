/* The game logic, 0x100a4a14-0x100a4fce: the build slots' progress, one step per tick, and
 * cancelling a build; 0x100a51a6-0x100a621e: the interface's build tables, what a sold
 * structure is worth, and which upgrades a player may repair. A
 * slot (see buildqueue.c) has +4 its total time (0: idle), +8 its progress, +0xc/+0x10 the
 * men and materials it costs, +0x14/+0x18 what was paid so far, +0x1c set when the
 * interface finishes it, +0x20/+0x24 the tab and bar light sprites, +0x28 the light frame. */
#include "iso_core.h"
#include "aibuild.h"
#include "unitinfo.h"
#include "intfwave.h"
#include "debugtime.h"
#include "buildinfo.h"
#include "buildqueue.h"
#include "playerinfo.h"
#include "buildtick.h"
#include "skirmish.h"

#define MSG ((uint32_t *)ORIG_PTR(0x101572c0))

static void light(uint32_t res, uint32_t fail)
{
    void *s = PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), res), 1);
    if (!s || !res)
        DebugStr((const char *)ORIG_PTR(fail));
    else
        SpriteSendMessage(IP(void *, 0x181e), s, 4, MSG);
}

/* (ours) a bridge (0x88-0x9f) the AI built went the units' way: added at (0, 0) without a
 * direction, where it cannot stand, so the AI never built one. In a skirmish it is placed as
 * the AI's structures are; the missions keep the original (see HIDDEN_AND_UNUSED.md) */
static void finish(uint8_t p, int32_t kind)
{
    if (kind >= 0x88 && kind <= 0x9f && skirmish_active())
        building_place_start(p, kind / 4);
    else if (kind < 0x40 || kind > 0x87)
        unit_place_new(p, (uint32_t)kind, I(uint8_t, p * ISO_PLAYER_SIZE + 0x1b9f), 0, 0, 0, 1);
    else
        building_place_start(p, kind / 4);
}

/* 0x100a4a14: each player's started build slots pay for this tick's progress (cost *
 * progress / time, less what was paid) and move on. A player short of men or materials
 * stops all building this tick (the local player is told once, waves 0x24 and 0x23). For
 * the local player the lights show the progress in 32 frames. A finished slot places its
 * unit or starts its building (or is left to the interface when +0x1c is set). The step
 * ends at the first finished slot. 0 when short, else 1 */
int32_t __cdecl build_slots_tick(void)
{
    for (uint8_t p = 0; (int32_t)p < I(int32_t, 0x1b1f); p++) {
        for (uint8_t s = 0; s < 4; s++) {
            uint8_t *sl = g_iso + s * 0x31 + p * 0xc4 + 0x2ca;
            if (!P(uint32_t, sl, 4))
                continue;
            uint32_t men = P(uint32_t, sl, 8) * P(uint32_t, sl, 0xc) / P(uint32_t, sl, 4) - P(uint32_t, sl, 0x14);
            uint32_t mat = P(uint32_t, sl, 8) * P(uint32_t, sl, 0x10) / P(uint32_t, sl, 4) - P(uint32_t, sl, 0x18);
            uint32_t *have_men = &I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b97);
            uint32_t *have_mat = &I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b9b);
            if (*have_men < men || *have_mat < mat) {
                if (I(uint32_t, 0x1b65) == p && !(I(uint8_t, 0x174) >> 1 & 1) && *have_men < men) {
                    I(uint8_t, 0x174) |= 2;
                    player_announce(p, 0x24, 1);
                }
                if (I(uint32_t, 0x1b65) == p && !(I(uint8_t, 0x174) >> 2 & 1) && *have_mat < mat) {
                    I(uint8_t, 0x174) |= 4;
                    player_announce(p, 0x23, 1);
                }
                return 0;
            }
            *have_men -= men;
            *have_mat -= mat;
            P(uint32_t, sl, 0x14) += men;
            P(uint32_t, sl, 0x18) += mat;
            if (I(uint32_t, 0x1b65) == p) {
                I(uint8_t, 0xd696) = 1;
                uint32_t f = (P(uint32_t, sl, 8) << 5) / P(uint32_t, sl, 4);
                if (P(uint8_t, sl, 0x28) != f) {
                    P(uint8_t, sl, 0x28) = (uint8_t)f;
                    if (I(uint8_t, 0xc33f) == s)
                        player_announce(p, 2, 0);
                    {
                        /* the frame goes into the message only when the tab light exists;
                         * otherwise the bar light gets the last message, as in the original */
                        void *t = PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), P(uint32_t, sl, 0x20)), 1);
                        if (!t || !P(uint32_t, sl, 0x20)) {
                            DebugStr((const char *)ORIG_PTR(0x10153f84));
                        } else {
                            MSG[3] = 0;
                            MSG[1] = f;
                            MSG[2] = f;
                            SpriteSendMessage(IP(void *, 0x181e), t, 4, MSG);
                        }
                    }
                    if (I(uint8_t, 0xc33f) == s)
                        light(P(uint32_t, sl, 0x24), 0x10153f9c);
                }
            }
            if (P(uint32_t, sl, 4) <= P(uint32_t, sl, 8)) {
                P(uint32_t, sl, 4) = 0;
                if (I(uint32_t, 0x1b65) == p) {
                    I(uint8_t, 0x174) &= 0xfd;
                    I(uint8_t, 0x174) &= 0xfb;
                    if (P(int32_t, sl, 0x1c))
                        build_script_run(s, 1, p);
                    else
                        finish(p, P(int32_t, sl, 0));
                    return 1;
                }
                finish(p, P(int32_t, sl, 0));
                return 1;
            }
            P(uint32_t, sl, 8)++;
        }
    }
    return 1;
}

/* IsoCancelBuild: cancels the player's build slot: what was paid (+0x14, +0x18) goes back
 * to its men and materials; for the local human player the slot's script runs (how 0)
 * first, and afterwards the interface is redrawn and the "cancelled" wave (0x2a) plays */
void __stdcall IsoCancelBuildC(uint8_t *iso, int32_t slot, int32_t player)
{
    g_iso_SET(iso);
    iso_debug_print();
    uint8_t *rec = g_iso + 0x2ca + slot * 0x31 + player * 0xc4;
    I(int32_t, player * ISO_PLAYER_SIZE + 0x1b97) += P(int32_t, rec, 0x14);
    I(int32_t, player * ISO_PLAYER_SIZE + 0x1b9b) += P(int32_t, rec, 0x18);
    int local = I(int32_t, player * ISO_PLAYER_SIZE + 0x1b69) == 1 && I(int32_t, ISO_LOCAL_PLAYER) == player;
    if (local)
        build_script_run((uint8_t)slot, 0, (uint8_t)player);
    memset(rec, 0, 0x31);
    P(int32_t, rec, 0) = -1;
    if (I(int32_t, player * ISO_PLAYER_SIZE + 0x1b69) == 1 && I(int32_t, ISO_LOCAL_PLAYER) == player) {
        I(uint8_t, 0xd696) = 1;
        player_announce((uint32_t)player, 0x2a, 1);
    }
}

/* IsoSetTabset: the interface's open tab (iso+0xc33f) */
void __stdcall IsoSetTabsetC(uint8_t *iso, uint8_t tab)
{
    g_iso_SET(iso);
    I(uint8_t, 0xc33f) = tab;
}

/* 0x100a5240: pays a structure being sold back to its player over the selling time (type
 * +0x90 - +0x8c steps): each step a share of what it is worth, the last step (`last`) the
 * remainders. Not for wall pieces 0x88, 0x90, 0x94, 0x9c. The local human player's
 * counters are redrawn */
void __cdecl sell_refund(uint32_t id, int32_t last, uint8_t player)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    int32_t k = P(int32_t, u, 0x10);
    if (k == 0x88 || k == 0x94 || k == 0x90 || k == 0x9c)
        return;
    uint8_t *t = PP(uint8_t *, u, 0x32);
    uint32_t steps = (uint32_t)(P(int32_t, t, 0x90) - P(int32_t, t, 0x8c));
    int32_t men, mat;
    sell_worth(id, &men, &mat);
    if (!last) {
        I(uint32_t, player * ISO_PLAYER_SIZE + 0x1b97) += (uint32_t)men / steps;
        I(uint32_t, player * ISO_PLAYER_SIZE + 0x1b9b) += (uint32_t)mat / steps;
    } else {
        I(uint32_t, player * ISO_PLAYER_SIZE + 0x1b97) += (uint32_t)men % steps;
        I(uint32_t, player * ISO_PLAYER_SIZE + 0x1b9b) += (uint32_t)mat % steps;
    }
    if (I(int32_t, player * ISO_PLAYER_SIZE + 0x1b69) == 1 && I(uint32_t, ISO_LOCAL_PLAYER) == player)
        I(uint8_t, 0xd696) = 1;
}

static int32_t ftol(long double v) { return (int32_t)(int64_t)v; }

/* 0x100a5423: ISO_CalcSellWorth: the kind's two costs (economy values 0 and 1), plus the
 * upgrade's (10 and 11) from level 2, scaled by the unit's share of its health, then halved
 * (a switch on the player's +0x1b9f halves for each of 0-3) */
void __cdecl sell_worth(uint32_t id, int32_t *men, int32_t *mat)
{
    DebugStr((const char *)ORIG_PTR(0x10153fe4), id);
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id), *econ = IP(uint8_t *, 0x18ec);
    int32_t *row = PP(int32_t *, econ, 0) + P(int32_t, u, 0xc) * P(int32_t, econ, 0x2c);
    *men = row[0];
    *mat = row[1];
    double r = (double)((long double)P(int16_t, u, 0xd6) / (long double)(int16_t)unit_max_health(u, 0));
    *men = ftol((long double)(uint32_t)*men * r);
    *mat = ftol((long double)(uint32_t)*mat * r);
    if (P(uint8_t, u, 0x30) > 1) {
        *men += ftol((long double)row[10] * r);
        *mat += ftol((long double)row[11] * r);
    }
    if (I(uint8_t, P(uint8_t, u, 0x14) * ISO_PLAYER_SIZE + 0x1b9f) <= 3)
        r = 0.5;
    *men = ftol((long double)(uint32_t)*men * r);
    *mat = ftol((long double)(uint32_t)*mat * r);
}

/* the first word of a loaded resource, or 0 when it cannot be loaded */
static int load_table(uint32_t res, uint32_t off)
{
    if (!RtLoad(IP(void *, ISO_APP), res))
        return 0;
    I(uint32_t, off) = *(uint32_t *)RtGetResource(IP(void *, ISO_APP), res);
    return 1;
}

/* IsoInitIntfOptions: the build buttons' table (iso+0x18dc), their states (iso+0x1b61) and
 * the interface's script (iso+0x182e) */
int32_t __stdcall IsoInitIntfOptionsC(uint8_t *iso, uint32_t table, uint32_t states, uint32_t script)
{
    g_iso_SET(iso);
    iso_debug_print();
    if (!RtLoad(IP(void *, ISO_APP), table)) {
        iso_debug_print();
        return 0;
    }
    I(uint32_t, 0x18dc) = *(uint32_t *)RtGetResource(IP(void *, ISO_APP), table);
    I(uint32_t, 0x1b61) = states;
    I(uint32_t, 0x182e) = script;
    return 1;
}

/* IsoRecalcBuildInfo: recounts every player's build levels (and the units of kind 0x7c) from
 * the units on the map, then updates the player's buttons */
void __stdcall IsoRecalcBuildInfoC(uint8_t *iso, uint32_t player)
{
    g_iso_SET(iso);
    DebugStr((const char *)ORIG_PTR(0x1015404c), player);
    memset(g_iso + 0x182, 0, 0x148);
    for (int32_t k = 0; k < I(int32_t, ISO_UNIT_COUNT); k++) {
        int32_t id = IP(int32_t *, ISO_UNIT_LIST)[k];
        if (!id || !IPA(uint8_t *, ISO_UNITS, id))
            continue;
        uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
        uint8_t *slot = &I(uint8_t, P(uint8_t, u, 0x14) * 0x29 + (P(int32_t, u, 0x10) >> 2) + 0x182);
        if (*slot < P(uint8_t, u, 0x30))
            *slot = P(uint8_t, u, 0x30);
        if (P(int32_t, u, 0x10) == 0x7c)
            I(int32_t, P(uint8_t, u, 0x14) * ISO_PLAYER_SIZE + 0x2e01)++;
    }
    IsoUpdateIntfOptionsC(iso, player);
}

/* IsoInitEconomyTable: the unit types' economy table (iso+0x18ec) */
int32_t __stdcall IsoInitEconomyTableC(uint8_t *iso, uint32_t table)
{
    g_iso_SET(iso);
    return load_table(table, 0x18ec);
}

/* IsoInitTechDependTables: the tables of what each side may build (iso+0x1968), what each
 * kind needs (iso+0x18e4) and a third (iso+0x1980); then all build levels are cleared */
int32_t __stdcall IsoInitTechDependTablesC(uint8_t *iso, uint32_t sides, uint32_t needs, uint32_t third)
{
    g_iso_SET(iso);
    if (!load_table(sides, 0x1968) || !load_table(needs, 0x18e4) || !load_table(third, 0x1980))
        return 0;
    memset(g_iso + 0x182, 0, 0x148);
    return 1;
}

/* IsoSetTechLevel: the player's tech tier (+0x1baa) */
void __stdcall IsoSetTechLevelC(uint8_t *iso, int32_t player, uint8_t level)
{
    g_iso_SET(iso);
    I(uint8_t, player * ISO_PLAYER_SIZE + 0x1baa) = level;
}

/* IsoUnitIsBuilt: whether the player has a unit of `kind` (build level at least 1) */
int32_t __cdecl IsoUnitIsBuiltC(uint8_t *iso, uint32_t kind, int32_t player)
{
    g_iso_SET(iso);
    return I(uint8_t, (kind >> 2) + player * 0x29 + 0x182) >= 1;
}

/* IsoBuildingOnTabset: the kind in the player's build slot, or -1 when the slot is idle */
int32_t __cdecl IsoBuildingOnTabsetC(uint8_t *iso, int32_t player, int32_t slot)
{
    g_iso_SET(iso);
    uint8_t *rec = g_iso + 0x2ca + slot * 0x31 + player * 0xc4;
    return P(int32_t, rec, 4) ? P(int32_t, rec, 0) : -1;
}

/* 0x100a60bb: whether the player's tech tier allows repairing/upgrading kind (a kind*4,
 * 0x50-0x80): each such kind has a row (0x28 + 0-9) of iso+0x1968; 0 for others */
int32_t __cdecl can_repair(uint8_t kind, uint8_t player)
{
    static const int8_t row[0x31] = {
        [0x00] = 0, [0x04] = 2, [0x10] = 9, [0x18] = 6, [0x1c] = 7,
        [0x20] = 5, [0x24] = 3, [0x28] = 4, [0x2c] = 1, [0x30] = 8,
    };
    static const uint8_t valid[0x31] = {
        [0x00] = 1, [0x04] = 1, [0x10] = 1, [0x18] = 1, [0x1c] = 1,
        [0x20] = 1, [0x24] = 1, [0x28] = 1, [0x2c] = 1, [0x30] = 1,
    };
    uint32_t k = (uint32_t)kind - 0x50;
    if (k > 0x30 || !valid[k])
        return 0;
    uint8_t *tt = IP(uint8_t *, 0x1968);
    uint8_t tier = I(uint8_t, player * ISO_PLAYER_SIZE + 0x1baa);
    return PP(int32_t *, tt, 0)[P(int32_t, tt, 0x2c) * (row[k] + 0x28) + tier];
}
