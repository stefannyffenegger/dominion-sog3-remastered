/* Ours (Phase 2): skirmish, a match against computer players.
 *
 * Prototype: a single-player game on a multiplayer map ($DOMINION_SKIRMISH=<starting units>,
 * $DOMINION_SKIRMISH_SEED to fix the start tiles for tests) gets the start of a network
 * match: every player of the map gets a start tile, its base object and its starting units,
 * as the host deals them (startpos.c). The map's own SET_COMPUTER_PLAYER records make the
 * others computer players. Each of them gets three fixed rules (defence, attacks on known
 * threats, scouting; the game keeps 60 rule records for all players) and a planner run with
 * its rules (skirmish_turn): the build order following depends.tbl, refineries on free wells
 * with Energy Beacons to bring power there, power kept ahead of the refineries (their yield
 * falls with the grid's load), units from the spare materials, scouting of the other start
 * positions and attack waves. */
#include "iso_core.h"
#include "skirmish.h"
#include "ringtest.h"
#include "objects.h"
#include "engineexp.h"
#include "crt.h"
#include "vision.h"
#include "status.h"
#include "aicommand.h"
#include "aibase.h"
#include "platform.h"
#include "aiglue.h"
#include "aislots.h"
#include "aibuild.h"
#include "unitinfo.h"
#include "power.h"
#include "orders2.h"
#include "aiconds.h"
#include "sectorpath.h"
#include "pathtable.h"

#define START_X(p) I(int32_t, (p) * ISO_PLAYER_SIZE + 0x2dc3)
#define START_Y(p) I(int32_t, (p) * ISO_PLAYER_SIZE + 0x2dc7)
#define AI GP(uint8_t *, 0x1018b604) /* the computer players, 0x143 bytes each */
#define START_UNITS ((const uint8_t *)ORIG_PTR(0x1013d6f8))

/* the AI's names (the scenario language's table): actions, conditions, comparisons */
enum { BUILD_STRUCTURE_AT = 3, BUILD_STRUCTURE = 4, UPGRADE = 22, STRIKE = 16, BUILD_UNIT = 5, ELIMINATE_BASE_ATTACK = 8, ELIMINATE_HIGHEST_THREATS = 9, RECON = 12,
       BASE_ATTACKED = 31, GAME_TIME = 39, MATERIAL = 41, STRUCT_COUNT = 45, TYPE_COUNT = 48,
       RESERVES = 52, RESERVES_TYPE = 53, THREATS = 57 };
enum { LT, LE, GT, GE, EQ, NE };
enum { RECON_UNIT = 15, BEACON = 16, ROCKET_TOWER = 18, MAIN_PLANT = 20, HEADQUARTERS = 21, REFINERY = 23, CHASSIS = 26, SEMICONDUCTOR = 27, PROPULSION = 28,
       WEAPON = 29, ARMOR = 30, COLONY = 31, POWER = 32, CANNON_TOWER = 17 };


#define ME -99 /* (in a step: this player) */

/* one rule of player p: steps of {name, b, c, d, e} as a DEFSLOT record has them, ended by {0} */
static void rule(int32_t p, const int32_t (*st)[5])
{
    ai_command(6, p);
    for (; st[0][0]; st++) {
        int32_t v[5];
        for (int j = 0; j < 5; j++)
            v[j] = st[0][j] == ME ? p : st[0][j];
        ai_command(8, v[0], v[1], v[2], v[3], v[4]);
    }
    ai_command(7);
}

#define RULE(...) do { const int32_t s_[][5] = {__VA_ARGS__, {0}}; rule(p, s_); } while (0)

static int g_active; /* this game is a skirmish */

/* the fixed rules (three records a player: the game keeps 60 for all players): defence,
 * attacks on known threats, scouting while none are known. The rest is skirmish_turn */
static void skirmish_rules(int32_t p)
{
    RULE({BASE_ATTACKED, 1}, {ELIMINATE_BASE_ATTACK, 1});
    RULE({THREATS, ME, GT, 0}, {ELIMINATE_HIGHEST_THREATS, 3});
    RULE({THREATS, ME, EQ, 0}, {GAME_TIME, GE, 3000}, {RECON, 2, 1});
}

/* an action of the AI's script language, as a rule step does it */
static void act(int32_t p, int32_t action, int32_t a, int32_t b, int32_t c, int32_t d)
{
    ai_callback((uint32_t)p, (Callback *)ai_action(action - 1), (uint32_t)a, (uint32_t)b, (uint32_t)c, (uint32_t)d);
}

#define LEVEL(p, kind) I(uint8_t, (p) * 41 + (kind) + 0x182) /* the player's best of a kind: 0, 1, 2 */
#define REFINED(p) I(int32_t, (p) * ISO_PLAYER_SIZE + 0x1b9b)

/* the player's units of `kind` (-1: its mobile fighters); with `at`, the first one's place */
static int32_t count(int32_t p, int32_t kind, int32_t *at)
{
    int32_t n = 0;
    for (int i = 0; i < I(int, ISO_UNIT_COUNT); i++) {
        uint32_t v = IP(uint32_t *, ISO_UNIT_LIST)[i];
        uint8_t *u = (int16_t)v ? iso_unit((int)(v & 0xffff)) : NULL;
        if (!u || P(uint8_t, u, U_PLAYER) != p)
            continue;
        int32_t k = P(int32_t, u, U_ID_TYPE) >> 2;
        if (kind == -1 ? (k <= 2 || (k >= 6 && k <= 14)) : k == kind) {
            if (at && !n)
                at[0] = P(int16_t, u, U_X), at[1] = P(int16_t, u, U_Y);
            n++;
        }
    }
    return n;
}

/* the most used power grid among the player's refineries, in percent (0 without one) */
static int32_t refinery_power(int32_t p)
{
    int32_t most = 0;
    for (int i = 0; i < I(int, ISO_UNIT_COUNT); i++) {
        uint32_t v = IP(uint32_t *, ISO_UNIT_LIST)[i];
        uint8_t *u = (int16_t)v ? iso_unit((int)(v & 0xffff)) : NULL;
        if (u && P(uint8_t, u, U_PLAYER) == p && P(int32_t, u, U_ID_TYPE) >> 2 == REFINERY) {
            int32_t used = power_percent((int16_t)(v & 0xffff));
            if (used > most)
                most = used;
        }
    }
    return most;
}

/* whether any player's refinery stands on the well at (x, y) */
static int well_taken(int32_t x, int32_t y)
{
    for (int i = 0; i < I(int, ISO_UNIT_COUNT); i++) {
        uint32_t v = IP(uint32_t *, ISO_UNIT_LIST)[i];
        uint8_t *u = (int16_t)v ? iso_unit((int)(v & 0xffff)) : NULL;
        if (u && P(int32_t, u, U_ID_TYPE) >> 2 == REFINERY && crt_abs(P(int16_t, u, U_X) - x) < 64 &&
            crt_abs(P(int16_t, u, U_Y) - y) < 64)
            return 1;
    }
    return 0;
}

/* the distance from (x, y) to the nearest energy well (any state), at most `most` */
static int32_t well_distance(int32_t x, int32_t y, int32_t most)
{
    for (int32_t i = 0; i < 0x28; i++) {
        uint8_t *w = g_iso + i * 0x2b + 0x1097;
        if (!P(uint8_t, w, 0x14))
            continue;
        int32_t d = crt_abs(P(int32_t, w, 4) - x) + crt_abs(P(int32_t, w, 8) - y);
        if (d < most)
            most = d;
    }
    return most;
}

/* a site for a structure of `kind` near (x, y): on a coarse grid (room for units between
 * buildings), nearest first, where the game lets it stand and at least 256 pixels from any
 * energy well (a refinery's footprint there stays free). 1 and the place in `at` */
static int site_near(int32_t p, int32_t kind, uint32_t side, int32_t x, int32_t y, int32_t *at)
{
    for (int32_t r = 1; r <= 6; r++)
        for (int32_t i = -r; i <= r; i++)
            for (int32_t j = -r; j <= r; j++) {
                if (crt_abs(i) != r && crt_abs(j) != r)
                    continue;
                int32_t px = (x + i * 160) & ~0x3f, py = (y + j * 96) & ~0x1f;
                if (well_distance(px, py, 256) < 256 ||
                    !build_spot_ok((uint32_t)p, kind, (int32_t)side, px, (uint32_t)py))
                    continue;
                at[0] = px, at[1] = py;
                return 1;
            }
    return 0;
}

/* one step toward a structure of `kind`: built when the player may, else its missing
 * prerequisite (depends.tbl) built or upgraded first. 1 when something was asked for */
static int want(int32_t p, int32_t kind, uint32_t side, const int32_t *base, int depth)
{
    if (can_build(p, kind, side, 0)) {
        int32_t at[2];
        if (site_near(p, kind, side, base[0], base[1], at))
            act(p, BUILD_STRUCTURE_AT, 1, kind, at[0], at[1]);
        else
            act(p, BUILD_STRUCTURE, 1, kind, 0, 0);
        return 1;
    }
    uint8_t *pre = IP(uint8_t *, 0x18e4);
    for (int32_t i = 0; i < 10 && depth < 4; i++) {
        int32_t r = PP(int32_t *, pre, 0)[P(int32_t, pre, 0x2c) * kind + i], need = 1;
        if (r == -1)
            break;
        if (r >= 1000)
            r -= 1000, need = 2;
        r >>= 2;
        if (LEVEL(p, r) >= need)
            continue;
        if (!LEVEL(p, r))
            return want(p, r, side, base, depth + 1);
        act(p, UPGRADE, 1, r, 0, 0);
        return 1;
    }
    return 0;
}

/* the next refinery: on the nearest free, grown well (state 2, not empty), or one Energy
 * Beacon nearer to it when its power does not reach it yet: the point nearest the well, on
 * the line to the base, where the game lets a beacon stand. 1 when something was asked for */
static int expand(int32_t p, uint32_t side, const int32_t *base)
{
    static uint32_t skip[8]; /* wells found unreachable, a bit each, until rechecked */
    if (I(uint32_t, 0x17dd) % 6000 < 200)
        skip[p] = 0;
    int32_t best = -1, bd = 0;
    for (int32_t i = 0; i < 0x28 && i < 32; i++) {
        uint8_t *w = g_iso + i * 0x2b + 0x1097;
        if (P(uint8_t, w, 0x14) != 2 || P(int32_t, w, 0xc) <= 0 || (skip[p] >> i & 1))
            continue;
        int32_t d = crt_abs(P(int32_t, w, 4) - base[0]) + crt_abs(P(int32_t, w, 8) - base[1]);
        if ((best == -1 || d < bd) && !well_taken(P(int32_t, w, 4), P(int32_t, w, 8)))
            best = i, bd = d;
    }
    if (best == -1)
        return 0;
    uint8_t *w = g_iso + best * 0x2b + 0x1097;
    int32_t wx = P(int32_t, w, 4), wy = P(int32_t, w, 8);
    if (build_spot_ok((uint32_t)p, REFINERY, (int32_t)side, wx, (uint32_t)wy)) {
        act(p, BUILD_STRUCTURE_AT, 1, REFINERY, wx, wy);
        return 1;
    }
    int32_t steps = bd / 32;
    for (int32_t k = 7; k < steps; k++) { /* (not within 224 pixels: its footprint) */
        int32_t x = wx + (base[0] - wx) * k / steps, y = wy + (base[1] - wy) * k / steps;
        if (build_spot_ok((uint32_t)p, BEACON, (int32_t)side, x & ~0x1f, (uint32_t)(y & ~0xf))) {
            act(p, BUILD_STRUCTURE_AT, 1, BEACON, x & ~0x1f, y & ~0xf);
            return 1;
        }
    }
    skip[p] |= 1u << best;
    return 0;
}

/* the first Main Plant's place: near the start where the game lets it stand, as far from
 * the energy wells as those places allow (it would block a refinery's footprint). 0 for
 * none */
static int main_plant_site(int32_t p, uint32_t side, int32_t *at)
{
    static const int8_t off[][2] = {{0, 3}, {0, -3}, {-2, 0}, {2, 0}, {-2, 3}, {2, 3}, {-2, -3}, {2, -3},
                                    {0, 6}, {0, -6}, {-4, 0}, {4, 0}};
    int32_t best = -1;
    for (unsigned k = 0; k < sizeof off / sizeof off[0]; k++) {
        int32_t x = START_X(p) + off[k][0] * 64, y = START_Y(p) + off[k][1] * 32;
        if (!build_spot_ok((uint32_t)p, MAIN_PLANT, (int32_t)side, x, (uint32_t)y))
            continue;
        int32_t d = well_distance(x, y, 0x7fffffff);
        if (d > best)
            best = d, at[0] = x, at[1] = y;
    }
    return best >= 0;
}

/* whether the player knows of an enemy (the condition FACT_PLAYERS_THREAT_COUNT_IS, index
 * 28 of the conditions) */
static int knows_enemy(int32_t p)
{
    return ai_condition_value(p, ai_global_condition(THREATS - 29), (uint32_t)p, GT, 0, 0) != 0;
}

/* until it knows of an enemy, the Recon units go to the other start positions in turn
 * (every player sees the start tiles on the map), in hops of at most 600 pixels every 300
 * ticks (the units' own paths fall short over long distances); the next start once one is
 * near, or after 6000 ticks */
static void scout(int32_t p, uint32_t now)
{
    static uint32_t next[8], target[8], since[8];
    if (now < next[p])
        return;
    next[p] = now + 300;
    if (knows_enemy(p))
        return;
    int32_t players = I(int32_t, 0x1b1f);
    if ((int32_t)(target[p] % (uint32_t)players) == p)
        target[p]++;
    int32_t q = (int32_t)(target[p] % (uint32_t)players), tx = START_X(q), ty = START_Y(q), near = 0;
    for (int i = 0; i < I(int, ISO_UNIT_COUNT); i++) {
        uint32_t v = IP(uint32_t *, ISO_UNIT_LIST)[i];
        uint8_t *u = (int16_t)v ? iso_unit((int)(v & 0xffff)) : NULL;
        if (!u || P(uint8_t, u, U_PLAYER) != p || P(int32_t, u, U_ID_TYPE) >> 2 != RECON_UNIT)
            continue;
        int32_t x = P(int16_t, u, U_X), y = P(int16_t, u, U_Y), d = crt_abs(tx - x) + crt_abs(ty - y);
        if (d < 300)
            near = 1;
        int32_t f = d > 600 ? 600 : d;
        if (d)
            unit_move_to(v & 0xffff, x + (tx - x) * f / d, (uint32_t)(y + (ty - y) * f / d), 0);
    }
    if (near || now - since[p] > 6000)
        target[p]++, since[p] = now;
}


/* a computer player's turn (with its rules): the base and economy first, in the order of the
 * plan; units when nothing it waits for needs the money; an attack on the enemy's Main
 * Plant when the army is large enough, larger each time, or after a while in any case */
static void skirmish_turn(int32_t p)
{
    static const int32_t plan[][2] = {{POWER, 1},         {COLONY, 1},  {REFINERY, 1}, {HEADQUARTERS, 1}, {REFINERY, 2},
                                      {CHASSIS, 1},       {POWER, 2},   {PROPULSION, 1}, {WEAPON, 1},     {ARMOR, 1},
                                      {REFINERY, 3},      {POWER, 3},   {SEMICONDUCTOR, 1}, {CANNON_TOWER, 2}, {POWER, 4},
                                      {REFINERY, 4},      {ROCKET_TOWER, 2}, {POWER, 5}};
    static const int32_t mix[] = {0, 1, 2, 6, 8, 10, 12, 14, 7, 9, 11, 13, 0, 1};
    static uint32_t next_attack[8], wave[8], turn[8];
    uint32_t side = P(uint8_t, AI + p * 0x143, 0xd), now = I(uint32_t, 0x17dd);
    int32_t base[2] = {START_X(p), START_Y(p)};
    int busy = 0;
    if (!count(p, MAIN_PLANT, base)) {
        int32_t at[2];
        if (main_plant_site(p, side, at))
            act(p, BUILD_STRUCTURE_AT, 1, MAIN_PLANT, at[0], at[1]);
        return;
    }
    /* a refinery yields max * (100 - used power %) / 100 + 1 (building_output): power
     * first whenever a refinery's grid is more than a fifth used */
    int32_t used = refinery_power(p);
    if (used > 20 && count(p, POWER, NULL) < 12)
        busy = want(p, POWER, side, base, 0);
    for (unsigned k = 0; k < sizeof plan / sizeof plan[0] && !busy; k++) {
        if (count(p, plan[k][0], NULL) >= plan[k][1])
            continue;
        busy = plan[k][0] == REFINERY ? expand(p, side, base) : want(p, plan[k][0], side, base, 0);
    }
    turn[p]++;
    scout(p, now);
    int32_t army = count(p, -1, NULL);
    /* units only with a refinery, and with materials left over for the plan */
    if (count(p, REFINERY, NULL) && REFINED(p) >= (busy ? 2500 : 800) && army < 40) {
        if (!count(p, RECON_UNIT, NULL) && can_build(p, RECON_UNIT, side, 0))
            act(p, BUILD_UNIT, RECON_UNIT, 0, 0, 0);
        for (unsigned k = 0; k < sizeof mix / sizeof mix[0]; k++) {
            int32_t u = mix[(turn[p] + k) % (sizeof mix / sizeof mix[0])];
            if (can_build(p, u, side, 0)) {
                act(p, BUILD_UNIT, u, 0, 0, 0);
                break;
            }
        }
    }
    if (!wave[p])
        wave[p] = 8, next_attack[p] = 9000;
    if (now >= next_attack[p] && (army >= (int32_t)wave[p] || (now >= 18000 && army >= 4))) {
        act(p, STRIKE, MAIN_PLANT, 0, 0, 0);
        if (wave[p] < 30)
            wave[p] += 4;
        next_attack[p] = now + 4000;
    }
}

int32_t __cdecl skirmish_active(void) { return g_active; }

void __cdecl skirmish_ai_turn(int32_t p)
{
    if (g_active)
        skirmish_turn(p);
}

void __cdecl skirmish_place_starts(void)
{
    char env[16];
    g_active = 0;
    if (!plat_getenv("DOMINION_SKIRMISH", env, sizeof env) || I(int32_t, 0x175))
        return;
    int units = crt_atoi(env);
    if (units < 1)
        units = 1;
    if (units > 10)
        units = 10;
    int32_t tiles[0x800], found = 0, players = I(int32_t, 0x1b1f), taken[0x800] = {0};
    for (int32_t i = 0; i < 0x800; i++) {
        uint16_t kind = P(uint16_t, IP(uint8_t *, 0x192c), i * 0x12 + 8);
        if (kind >= 0x6f && kind <= 0x77)
            tiles[found++] = i;
    }
    if (players < 1 || players > found)
        return;
    /* the start tiles are dealt at random; $DOMINION_SKIRMISH_SEED fixes them (tests) */
    crt_srand(plat_getenv("DOMINION_SKIRMISH_SEED", env, sizeof env) ? (uint32_t)crt_atoi(env) : (uint32_t)crt_time(NULL));
    for (int32_t p = 0; p < players; p++) {
        int32_t s;
        do
            s = crt_rand() % found;
        while (taken[s]);
        taken[s] = 1;
        int32_t t = tiles[s];
        START_X(p) = P(int16_t, IP(uint8_t *, 0x192c), t * 0x12 + 4) - 0x20;
        START_Y(p) = P(int16_t, IP(uint8_t *, 0x192c), t * 0x12 + 6) - 0x10;
        uint8_t facing = (uint8_t)(crt_rand() % 8);
        int ai = I(int32_t, p * ISO_PLAYER_SIZE + 0x1b69) == 2;
        if (ai)
            ai_command(2, p, 1); /* DEFBASE: the start kit is its base */
        uint8_t side = I(uint8_t, p * ISO_PLAYER_SIZE + 0x1b9f);
        int32_t kind = side + 0x78;
        uint8_t *objs = IP(uint8_t *, 0x1930);
        int32_t info = P(int32_t, PTR32_AT(uint8_t *, objs, 0), P(int32_t, objs, 0x2c) * kind * 4 + 0xc);
        IsoAddObjectC(g_iso, kind, START_X(p), START_Y(p), info, -1, -1);
        int32_t cells[20], at[2] = {START_X(p), START_Y(p)};
        for (int32_t n = 0, ring = 1; n < units; ring++)
            n += ring_cells(at, ring, cells + n * 2, units - n);
        for (int32_t u = 0; u < units; u++)
            IsoAddUnitC(g_iso, (int)p, (uint32_t)START_UNITS[u] + side, side, cells[u * 2], (uint32_t)cells[u * 2 + 1],
                        facing, 1, 0, 0);
        if (ai) {
            ai_set_base_squad(p, -1); /* DEFBASE_END (ai_command 3 ends player 0's) */
            skirmish_rules(p);
            g_active = 1;
        }
    }
    int32_t me = I(int32_t, ISO_LOCAL_PLAYER); /* (as net_start) */
    iso_reveal(START_X(me), START_Y(me), (uint32_t)me, 8, 0xffffffff, 0, 0);
    view_scroll_to(START_X(me), START_Y(me));
}
