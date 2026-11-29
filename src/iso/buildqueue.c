/* The game logic, 0x100a3ef9-0x100a4a14: the players' build slots (iso+0x2ca + player*0xc4
 * + slot*0x31, four per player: +0 the unit kind or -1, +4 its time, +8 1 when the time is
 * 1, +0xc/+0x10 its two costs, +0x1c the script to run when done, +0x20/+0x24 more of its
 * caller's values, +0x29/+0x2d the script's arguments), starting a build, the men and
 * materials counters' setup, and an upgrade's base kind. */
#include "iso_core.h"
#include "debugtime.h"
#include "buildinfo.h"
#include "buildqueue.h"

#define ai_event ORIG(void(__cdecl *)(uint32_t, int, uint32_t, int), 0x100e42a6)

/* 0x100a3ef9: cancels the player's build slot of unit kind index `kind` (slots 2-3 only when
 * started, +4): the interface (local player) or the AI is told, and the slot cleared */
void __cdecl build_slot_cancel(uint8_t player, int32_t kind)
{
    uint8_t s;
    int32_t *slot = 0;
    for (s = 0; s < 4; s++) {
        slot = (int32_t *)(g_iso + s * 0x31 + player * 0xc4 + 0x2ca);
        if (slot[0] > -1 && (s < 2 || slot[1]) && slot[0] >> 2 == kind)
            break;
    }
    if (s >= 4)
        return;
    for (int k = 0; k < 10; k++)
        iso_debug_print();
    if (I(uint8_t, 0x1b65) == player) {
        if (slot[7])
            build_script_run(s, 2, player);
    } else if (!I(int32_t, 0x175)) {
        ai_event(player, 2, (uint32_t)slot[0], 0);
    }
    memset(g_iso + s * 0x31 + player * 0xc4 + 0x2ca, 0, 0x31);
    slot[0] = -1;
}

/* IsoUpdateMMString */
void __stdcall IsoUpdateMMStringC(uint8_t *iso)
{
    g_iso = iso;
    counters_update();
}

/* IsoSetMenMat: sets the player's men (+0x1b97) and materials (+0x1b9b) */
void __stdcall IsoSetMenMatC(uint8_t *iso, int32_t player, int32_t men, int32_t mat)
{
    g_iso = iso;
    I(int32_t, player * ISO_PLAYER_SIZE + 0x1b97) = men;
    I(int32_t, player * ISO_PLAYER_SIZE + 0x1b9b) = mat;
}

/* IsoInitMenMatStrings: the script variables, sprites and positions of the counters */
void __stdcall IsoInitMenMatStringsC(uint8_t *iso, uint32_t men_var, uint32_t mat_var, uint32_t men_sprite,
                                     uint32_t men_pos, uint32_t mat_sprite, uint32_t mat_pos, uint32_t font,
                                     uint32_t c34a, uint32_t c346, uint32_t c342)
{
    g_iso = iso;
    I(uint32_t, 0x1ab6) = men_var;
    I(uint32_t, 0x1aaa) = mat_var;
    I(uint32_t, 0x1ab2) = men_sprite;
    I(uint32_t, 0x1aae) = men_pos;
    I(uint32_t, 0x1aa6) = mat_sprite;
    I(uint32_t, 0x1aa2) = mat_pos;
    I(uint32_t, 0x17bd) = font;
    I(uint32_t, 0xc346) = c346;
    I(uint32_t, 0xc342) = c342;
    I(uint32_t, 0xc34a) = c34a;
}

/* IsoInitBuildStart: fills the player's build slot for the kind (the kind's slot, +0xcc of
 * iso+0x197c). The time is `time`, or 1 while 0x10153bd0 is set, or the kind's economy value
 * 2: for an upgrade of a kind the player already has, each such unit after the first (of
 * the needed level) takes a quarter off (0x10113210), at least 1. The costs are `cost0` and
 * `cost1`, or the economy values 0 and 1 */
void __stdcall IsoInitBuildStartC(uint8_t *iso, int32_t player, uint32_t kind, int32_t script, int32_t a5,
                                  int32_t a6, int32_t arg1, int32_t arg2, int32_t cost0, int32_t cost1, int32_t time)
{
    g_iso = iso;
    iso_debug_print();
    uint8_t *rt = I(uint8_t *, 0x197c), *econ = I(uint8_t *, 0x18ec);
    uint8_t slot = (uint8_t)P(int32_t *, rt, 0)[P(int32_t, rt, 0x2c) * (int32_t)kind + 0x33];
    uint8_t *rec = g_iso + 0x2ca + slot * 0x31 + player * 0xc4;
    memset(rec, 0, 0x31);
    P(int32_t, rec, 0) = -1;
    int32_t *ev = P(int32_t *, econ, 0) + P(int32_t, econ, 0x2c) * (int32_t)kind;
    if (G(int32_t, 0x10153bd0)) {
        P(int32_t, rec, 4) = 1;
    } else if (time == -1) {
        int32_t t = ev[2];
        if (!(kind >= 0x40 && kind <= 0x9f) && !(kind <= 7)) {
            int32_t base = (int32_t)(kind & ~3u);
            uint8_t level = 1;
            int32_t seen = 0;
            if (upgrade_base(&base, &level, (uint8_t)player))
                for (int32_t k = 0; k < I(int32_t, ISO_UNIT_COUNT); k++) {
                    uint16_t id = (uint16_t)I(int32_t *, ISO_UNIT_LIST)[k];
                    uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
                    if (!u || P(uint8_t, u, 0x14) != player || P(int32_t, u, 0x10) != base)
                        continue;
                    if (level > 1 && P(uint8_t, u, 0x30) == 1)
                        continue;
                    if (seen++)
                        t -= (int32_t)(int64_t)((long double)t * G(double, 0x10113210));
                }
        }
        if (t < 1)
            t = 1;
        P(int32_t, rec, 4) = t;
    } else {
        P(int32_t, rec, 4) = time;
    }
    P(int32_t, rec, 0xc) = cost0 == -1 ? ev[0] : cost0;
    P(int32_t, rec, 0x10) = cost1 == -1 ? ev[1] : cost1;
    P(int32_t, rec, 0) = (int32_t)kind;
    P(int32_t, rec, 0x1c) = script;
    P(int32_t, rec, 0x20) = a5;
    P(int32_t, rec, 0x24) = a6;
    P(int32_t, rec, 0x29) = arg1;
    P(int32_t, rec, 0x2d) = arg2;
    if (P(int32_t, rec, 4) == 1)
        P(int32_t, rec, 8) = 1;
}

/* 0x100a474d: the kind an upgrade (`*kind`, a kind*4) is built on: from the upgrade table
 * (iso+0x18dc, 40 rows, -666 unused, +8 the kind) the last of its prerequisites
 * (iso+0x18e4), with `*level` 2 for a +1000 one. 0 if it is no upgrade, not at the player's
 * tech tier, or has 10 prerequisites */
int32_t __cdecl upgrade_base(int32_t *kind, uint8_t *level, uint8_t player)
{
    uint8_t *up = I(uint8_t *, 0x18dc), *tt = I(uint8_t *, 0x1968), *pre = I(uint8_t *, 0x18e4);
    for (int32_t i = 0; i < 0x28; i++) {
        int32_t *row = P(int32_t *, up, 0) + P(int32_t, up, 0x2c) * i;
        if (row[0] == -666 || *kind != row[2])
            continue;
        int32_t v = row[2] >> 2;
        uint8_t tier = I(uint8_t, player * ISO_PLAYER_SIZE + 0x1baa);
        if (!P(int32_t *, tt, 0)[P(int32_t, tt, 0x2c) * v + tier])
            return 0;
        for (int32_t j = 0; j < 10; j++) {
            int32_t r = P(int32_t *, pre, 0)[P(int32_t, pre, 0x2c) * v + j];
            if (r != -1) {
                *kind = r;
                continue;
            }
            if (*kind >= 1000) {
                *level = 2;
                *kind -= 1000;
            }
            return 1;
        }
        return 0;
    }
    return 0;
}

/* 0x100a48d2: ISO_RunBuildCompleteScript: runs the script of the player's build slot
 * (+0x1c), if any, with its two arguments and `how` (1 done, 2 cancelled, 0 from
 * IsoCancelBuild) */
int32_t __cdecl build_script_run(uint8_t slot, uint8_t how, uint8_t player)
{
    DebugStr((const char *)ORIG_PTR(0x10153f5c), slot, how, player);
    uint8_t *rec = g_iso + 0x2ca + slot * 0x31 + player * 0xc4;
    if (!P(int32_t, rec, 0x1c))
        return 0;
    uint8_t msg[0x22];
    memset(msg, 0, sizeof msg);
    P(int32_t, msg, 2) = P(int32_t, rec, 0x1c);
    msg[9] = 3;
    P(int32_t, msg, 0xa) = P(int32_t, rec, 0x29);
    P(int32_t, msg, 0xe) = P(int32_t, rec, 0x2d);
    P(int32_t, msg, 0x12) = how;
    return RtRunMsg(I(void *, 0x180e), msg);
}
