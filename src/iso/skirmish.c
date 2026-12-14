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
 * positions and attack waves. Where an enemy start lies across water (the map's ground in
 * parts that are not connected), it builds a bridge there, bringing power to its place with
 * beacons, and its scouts find their way over the bridges. It upgrades its structures from
 * what is left over (Power Plants and Colonies first when power or men run short; the
 * factories for the Level 2 units), and with no Main Plant, Headquarters or Refinery and no
 * materials for a new Main Plant it gives up after a while.
 *
 * Levels (the host picks them in the lobby, DPIsComputerPlayer): Easy, Normal and Hard get
 * the same materials and men as anyone; they differ in how often they look at their base,
 * how far they build up (Colonies, refineries, towers, the factories' upgrades), the size of
 * the army and when and how hard they attack (g_levels). Men are what a computer player runs
 * short of first: a Colony makes one man every 120 ticks (four when upgraded) and units cost
 * 1 (soldiers) to 100, so every Colony is upgraded as soon as it can be paid for, and units
 * are bought from what the plan's next structure leaves over. */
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
#include "pathtable.h"
#include "bridgeadd.h"
#include "aidata.h"
#include "aiactivate.h"
#include "imports.h"
#include "targets.h"
#include "aitasks.h"
#include "aihandlers.h"
#include "buildtick.h"
#include "ailists.h"
#include "netbatch.h"
#include "nethandlers.h"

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
       WEAPON = 29, ARMOR = 30, COLONY = 31, POWER = 32, UMBILICAL = 33, CANNON_TOWER = 17, BRIDGE = 34, BRIDGE2 = 37 };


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
static uint8_t g_net_ai; /* (network game, host) the players this game's AI runs, a bit each */

/* each computer player's planner state, cleared when a game starts */
static struct Planner {
    uint32_t well_skip;              /* wells found unreachable, a bit each, until rechecked */
    uint32_t scout_next, scout_target, scout_since, march_next, hunt;
    uint32_t attack_next, wave, turn;
    uint32_t bridge_next;            /* when the bridge's place is looked for again */
    int32_t site[3];                 /* the bridge's place: x, y, its type (0: none) */
    int32_t beacons, closest, last[2]; /* beacons brought toward it, the nearest, the last */
    int32_t bad[8][2], bad_n;        /* places given up (no way to bring power there) */
    uint32_t upgrade_next;           /* when the next upgrade may be asked for */
    uint32_t beaten_since;           /* since when it has had no way back (0: it has one) */
    int32_t gave_up;
} g_plan[8];

/* the fixed rules (three records a player: the game keeps 60 for all players): defence,
 * attacks on known threats, scouting while none are known. The rest is skirmish_turn */
static void skirmish_rules(int32_t p)
{
    RULE({BASE_ATTACKED, 1}, {ELIMINATE_BASE_ATTACK, 1});
    RULE({THREATS, ME, GT, 0}, {ELIMINATE_HIGHEST_THREATS, 3});
    RULE({THREATS, ME, EQ, 0}, {GAME_TIME, GE, 3000}, {RECON, 2, 1});
}

#define AI_TASK(t, off) P(int32_t, GP(uint8_t *, 0x1018b600), (t) * 0x74 + (off)) /* (2000 of them) */
static int pending(int32_t p, int32_t kind);

/* an action of the AI's script language, as a rule step does it; a unit or structure only
 * when no request for it waits already (see requests_prune) */
static void act(int32_t p, int32_t action, int32_t a, int32_t b, int32_t c, int32_t d)
{
    if ((action == BUILD_UNIT && pending(p, -1)) || ((action == BUILD_STRUCTURE || action == BUILD_STRUCTURE_AT) && pending(p, b)))
        return;
    ai_callback((uint32_t)p, (Callback *)ai_action(action - 1), (uint32_t)a, (uint32_t)b, (uint32_t)c, (uint32_t)d);
}

#define LEVEL(p, kind) I(uint8_t, (p) * 41 + (kind) + 0x182) /* the player's best of a kind: 0, 1, 2 */
#define REFINED(p) I(int32_t, (p) * ISO_PLAYER_SIZE + 0x1b9b)
#define MEN(p) I(int32_t, (p) * ISO_PLAYER_SIZE + 0x1b97) /* (units only while 120 are left for structures) */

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

/* whether a structure of `kind` may stand at (x, y): the game's test, for places well inside
 * the map only (the footprint test reads the map's cells without checking its edges) */
static int spot_ok(uint32_t p, int32_t kind, int32_t side, int32_t x, uint32_t y)
{
    return point_on_map(x - 192, (int32_t)y - 128) && point_on_map(x + 192, (int32_t)y + 128) &&
           build_spot_ok(p, kind, side, x, y);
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
                    !spot_ok((uint32_t)p, kind, (int32_t)side, px, (uint32_t)py))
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

/* what carries the power further: a Power Umbilical (reach 8), which comes with the
 * beacon; an Energy Beacon (reach 2, a fence post) only while no umbilical can be built */
static int32_t relay(int32_t p, uint32_t side)
{
    return can_build(p, UMBILICAL, side, 0) ? UMBILICAL : BEACON;
}

/* the next refinery: on the nearest free, grown well (state 2, not empty), or one power
 * relay nearer to it when its power does not reach it yet: the point nearest the well, on
 * the line to the base, where the game lets a relay stand. 1 when something was asked for */
static int expand(int32_t p, uint32_t side, const int32_t *base)
{
    if (I(uint32_t, 0x17dd) % 6000 < 200)
        g_plan[p].well_skip = 0;
    int32_t best = -1, bd = 0;
    for (int32_t i = 0; i < 0x28 && i < 32; i++) {
        uint8_t *w = g_iso + i * 0x2b + 0x1097;
        if (P(uint8_t, w, 0x14) != 2 || P(int32_t, w, 0xc) <= 0 || (g_plan[p].well_skip >> i & 1))
            continue;
        int32_t d = crt_abs(P(int32_t, w, 4) - base[0]) + crt_abs(P(int32_t, w, 8) - base[1]);
        if ((best == -1 || d < bd) && !well_taken(P(int32_t, w, 4), P(int32_t, w, 8)))
            best = i, bd = d;
    }
    if (best == -1)
        return 0;
    uint8_t *w = g_iso + best * 0x2b + 0x1097;
    int32_t wx = P(int32_t, w, 4), wy = P(int32_t, w, 8);
    if (spot_ok((uint32_t)p, REFINERY, (int32_t)side, wx, (uint32_t)wy)) {
        act(p, BUILD_STRUCTURE_AT, 1, REFINERY, wx, wy);
        return 1;
    }
    int32_t steps = bd / 32, rk = relay(p, side);
    for (int32_t k = 7; k < steps; k++) { /* (not within 224 pixels: its footprint) */
        int32_t x = wx + (base[0] - wx) * k / steps, y = wy + (base[1] - wy) * k / steps;
        if (spot_ok((uint32_t)p, rk, (int32_t)side, x & ~0x1f, (uint32_t)(y & ~0xf))) {
            act(p, BUILD_STRUCTURE_AT, 1, rk, x & ~0x1f, y & ~0xf);
            return 1;
        }
    }
    g_plan[p].well_skip |= 1u << best;
    return 0;
}

/* ---- the ground: the connected parts of the path table's open cells, and bridges ---- */

static int16_t g_part[0x10000];   /* per map cell: its part of the ground, -1 where blocked */
static int16_t g_cxy[0x10000][2]; /* a map cell's centre */
static int32_t g_cells, g_cols, g_parts;
static uint64_t g_reach[8];       /* the parts (below 64) each player's ground reaches, bridges included */
static int32_t g_bridges, g_bridge[32][6]; /* the bridges on the map: each end's part, then x, y */

/* the map cells next to cell c (staggered rows: the diagonal neighbours lean by the row's
 * parity); their number */
static int neighbours(int32_t c, int32_t *out)
{
    int32_t rows = g_cells / g_cols, r = c / g_cols, k = c % g_cols, o = (r & 1) ? 1 : -1, n = 0;
    const int32_t nb[8][2] = {{r - 2, k}, {r + 2, k}, {r, k - 1}, {r, k + 1}, {r - 1, k}, {r + 1, k}, {r - 1, k + o}, {r + 1, k + o}};
    for (int j = 0; j < 8; j++)
        if (nb[j][0] >= 0 && nb[j][0] < rows && nb[j][1] >= 0 && nb[j][1] < g_cols)
            out[n++] = nb[j][0] * g_cols + nb[j][1];
    return n;
}

/* the parts of the ground (flood fill over the path table's cells that are not blocked) and
 * each cell's centre; once a game */
static void ground_parts(void)
{
    uint8_t *t = IP(uint8_t *, 0xe113);
    g_cells = g_parts = 0;
    if (!t || P(int16_t, t, 0x18) * P(int16_t, t, 0x1a) > 0x10000)
        return;
    g_cols = P(int16_t, t, 0x1a);
    g_cells = P(int16_t, t, 0x18) * g_cols;
    uint8_t *c = PP(uint8_t *, t, 0x1c);
    static int32_t queue[0x10000];
    for (int32_t i = 0; i < g_cells; i++)
        g_part[i] = -1, g_cxy[i][0] = g_cxy[i][1] = -0x8000;
    for (int32_t i = 0; i < g_cells; i++) {
        if (c[i] == 0xff || g_part[i] >= 0)
            continue;
        int32_t head = 0, tail = 0;
        queue[tail++] = i;
        g_part[i] = (int16_t)g_parts;
        while (head < tail) {
            int32_t nb[8], n = neighbours(queue[head++], nb);
            for (int j = 0; j < n; j++)
                if (c[nb[j]] != 0xff && g_part[nb[j]] < 0)
                    g_part[nb[j]] = (int16_t)g_parts, queue[tail++] = nb[j];
        }
        g_parts++;
    }
    for (int32_t y = 1 - I(int32_t, 0xd71e); y < I(int32_t, 0xd6f5) - I(int32_t, 0xd71e); y += 16)
        for (int32_t x = 1 - I(int32_t, 0xd709); x < I(int32_t, 0xd6f1) - I(int32_t, 0xd709); x += 32) {
            int tx = x, ty = y, sx, sy;
            int32_t k = IsoVTilePos(g_iso, &tx, &ty, &sx, &sy);
            if (k >= 0 && k < g_cells && g_cxy[k][0] == -0x8000)
                g_cxy[k][0] = (int16_t)(sx + 0x20), g_cxy[k][1] = (int16_t)(sy + 0x10);
        }
}

/* the part at (x, y), or the nearest within `r` pixels that is not `not`; -1 for none */
static int32_t part_near(int32_t x, int32_t y, int32_t r, int32_t not)
{
    int32_t best = -1, bd = 0x7fffffff;
    for (int32_t i = -r; i <= r; i += 16)
        for (int32_t j = -r; j <= r; j += 16) {
            int32_t d = crt_abs(i) + crt_abs(j) * 2;
            if (d >= bd || !point_on_map(x + i, y + j))
                continue;
            int tx = x + i, ty = y + j, a, b;
            int32_t k = IsoVTilePos(g_iso, &tx, &ty, &a, &b);
            if (k >= 0 && k < g_cells && g_part[k] >= 0 && g_part[k] != not)
                best = g_part[k], bd = d;
        }
    return best;
}

/* the parts player p's ground reaches from its start, across every bridge on the map (any
 * player's: a bridge in place is finished, its two ends linked into the paths) */
static void reach_update(int32_t p)
{
    int32_t (*ends)[6] = g_bridge, n = 0, s = part_near(START_X(p), START_Y(p), 128, -1);
    g_reach[p] = s >= 0 && s < 64 ? 1ull << s : 0;
    for (int i = 0; i < I(int, ISO_UNIT_COUNT) && n < 32; i++) {
        uint32_t v = IP(uint32_t *, ISO_UNIT_LIST)[i];
        uint8_t *u = (int16_t)v ? iso_unit((int)(v & 0xffff)) : NULL;
        if (!u || P(int32_t, u, U_ID_TYPE) < 0x88 || P(int32_t, u, U_ID_TYPE) > 0x9f || P(int16_t, u, 0xf8))
            continue;
        uint8_t *last = u;
        for (int k = 0; k < 64 && P(int16_t, last, 0xf6) && iso_unit(P(uint16_t, last, 0xf6)); k++)
            last = iso_unit(P(uint16_t, last, 0xf6));
        int32_t a = part_near(P(int16_t, u, U_X), P(int16_t, u, U_Y), 128, -1);
        int32_t b = part_near(P(int16_t, last, U_X), P(int16_t, last, U_Y), 128, a);
        if (a >= 0 && a < 64 && b >= 0 && b < 64) {
            ends[n][0] = a, ends[n][1] = b;
            ends[n][2] = P(int16_t, u, U_X), ends[n][3] = P(int16_t, u, U_Y);
            ends[n][4] = P(int16_t, last, U_X), ends[n][5] = P(int16_t, last, U_Y);
            n++;
        }
    }
    g_bridges = n;
    for (int changed = 1; changed;) {
        changed = 0;
        for (int32_t k = 0; k < n; k++)
            for (int e = 0; e < 2; e++)
                if ((g_reach[p] >> ends[k][e] & 1) && !(g_reach[p] >> ends[k][!e] & 1))
                    g_reach[p] |= 1ull << ends[k][!e], changed = 1;
    }
}

/* the bridge footprint test without the status line's messages: the length (cells) of the
 * way across the water, 0 where a bridge of `type` cannot stand at (x, y) */
static uint32_t bridge_fits(int32_t p, uint32_t type, int32_t x, int32_t y, int32_t power, int32_t *dir)
{
    int32_t quiet = I(int32_t, 0x16c);
    I(int32_t, 0x16c) = 1;
    uint32_t len = IsoCheckBridgeFootprint(g_iso, type, x, (uint32_t)y, power, (uint32_t)p, dir, 1);
    I(int32_t, 0x16c) = quiet;
    return len == 0xffffffff ? 0 : len;
}

/* the enemy start nearest the base that player p's ground does not reach; -1 for none */
static int32_t unreached_enemy(int32_t p, const int32_t *base)
{
    int32_t best = -1, bd = 0x7fffffff;
    for (int32_t q = 0; q < I(int32_t, 0x1b1f); q++) {
        int32_t s = part_near(START_X(q), START_Y(q), 128, -1);
        if (q == p || s < 0 || s >= 64 || (g_reach[p] >> s & 1))
            continue;
        int32_t d = crt_abs(START_X(q) - base[0]) + crt_abs(START_Y(q) - base[1]);
        if (d < bd)
            best = q, bd = d;
    }
    return best;
}

/* the best place for a bridge toward start q: on a shore cell of the ground the player
 * reaches, the way across landing on ground it does not; the nearest to the base plus the
 * far end's distance to q. 1 and x, y, the type in `site` */
static int bridge_site(int32_t p, uint32_t side, const int32_t *base, int32_t q, int32_t *site)
{
    static const int8_t way[8][2] = {{0, 0}, {1, 1}, {0, 0}, {-1, 1}, {0, 0}, {-1, -1}, {0, 0}, {1, -1}};
    int32_t bd = 0x7fffffff;
    uint8_t *c = PP(uint8_t *, IP(uint8_t *, 0xe113), 0x1c);
    for (int32_t i = 0; i < g_cells; i++) {
        if (g_part[i] < 0 || g_part[i] >= 64 || !(g_reach[p] >> g_part[i] & 1) || g_cxy[i][0] == -0x8000)
            continue;
        int32_t nb[8], n = neighbours(i, nb), shore = 0;
        for (int j = 0; j < n; j++)
            shore |= c[nb[j]] == 0xff;
        if (!shore)
            continue;
        int32_t x = g_cxy[i][0], y = g_cxy[i][1];
        int32_t near = crt_abs(x - base[0]) + crt_abs(y - base[1]), given_up = 0;
        if (near >= bd)
            continue;
        for (int32_t k = 0; k < g_plan[p].bad_n; k++)
            given_up |= crt_abs(g_plan[p].bad[k][0] - x) + crt_abs(g_plan[p].bad[k][1] - y) < 192;
        if (given_up)
            continue;
        for (int32_t kind = BRIDGE; kind <= BRIDGE2; kind += BRIDGE2 - BRIDGE) {
            uint32_t type = (uint32_t)kind * 4 + side;
            int32_t dir = -1;
            uint32_t len = bridge_fits(p, type, x, y, 0, &dir);
            if (!len || dir < 0 || dir > 7 || !way[dir][0])
                continue;
            int32_t fx = x + way[dir][0] * 32 * (int32_t)len, fy = y + way[dir][1] * 16 * (int32_t)len;
            int32_t f = part_near(fx, fy, 64, g_part[i]);
            if (f < 0 || f >= 64 || (g_reach[p] >> f & 1))
                continue;
            int32_t d = near + crt_abs(fx - START_X(q)) + crt_abs(fy - START_Y(q));
            if (d < bd)
                bd = d, site[0] = x, site[1] = y, site[2] = (int32_t)type;
        }
    }
    return bd != 0x7fffffff;
}

/* when an enemy start lies across water: a bridge toward it (its prerequisites first), with
 * Energy Beacons to bring power to its place (as for wells). 1 when something was asked for */
static int bridge_step(int32_t p, uint32_t side, const int32_t *base)
{
    struct Planner *pl = &g_plan[p];
    int32_t *site = pl->site;
    if (!g_cells)
        return 0;
    reach_update(p);
    int32_t q = unreached_enemy(p, base);
    if (q < 0)
        return 0;
    uint32_t now = I(uint32_t, 0x17dd);
    if (!site[2] || now >= pl->bridge_next) {
        int32_t was[2] = {site[0], site[1]};
        pl->bridge_next = now + 2000;
        site[2] = 0;
        if (!bridge_site(p, side, base, q, site))
            return 0;
        if (site[0] != was[0] || site[1] != was[1])
            pl->beacons = 0, pl->closest = 0x7fffffff;
    }
    int32_t kind = site[2] >> 2, x = site[0], y = site[1], dir;
    if (!can_build(p, kind, side, 0))
        return want(p, kind, side, base, 0);
    if (bridge_fits(p, (uint32_t)site[2], x, y, 1, &dir)) {
        act(p, BUILD_STRUCTURE_AT, 1, kind, x, y);
        return 1;
    }
    /* a power relay on the place nearest the bridge's where one may stand (in reach of the
     * power already there), not within 160 pixels of it (the bridge's footprint); while each
     * one gets nearer, at most 16 for a place: else that place is given up */
    int32_t best = 0x7fffffff, at[2] = {0, 0}, rk = relay(p, side);
    for (int32_t i = -1024; i <= 1024; i += 64)
        for (int32_t j = -512; j <= 512; j += 32) {
            int32_t d = crt_abs(i) + crt_abs(j) * 2;
            if (d < 160 || d >= best)
                continue;
            int32_t bx = (x + i) & ~0x1f, by = (y + j) & ~0xf;
            if (spot_ok((uint32_t)p, rk, (int32_t)side, bx, (uint32_t)by))
                best = d, at[0] = bx, at[1] = by;
        }
    if (best != 0x7fffffff && pl->beacons < 16 && (best < pl->closest || (at[0] == pl->last[0] && at[1] == pl->last[1]))) {
        if (at[0] != pl->last[0] || at[1] != pl->last[1])
            pl->beacons++, pl->last[0] = at[0], pl->last[1] = at[1];
        pl->closest = best;
        act(p, BUILD_STRUCTURE_AT, 1, rk, at[0], at[1]);
        return 1;
    }
    if (pl->bad_n < 8)
        pl->bad[pl->bad_n][0] = x, pl->bad[pl->bad_n][1] = y, pl->bad_n++;
    site[2] = 0;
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
        if (!spot_ok((uint32_t)p, MAIN_PLANT, (int32_t)side, x, (uint32_t)y))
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

/* the next place on the ground's way from (x, y) to part `to`: (x, y) itself in that part;
 * else the nearer end of the first bridge on the way (breadth first over the bridges), its
 * far end once there. 0 without a way */
static int way_point(int32_t x, int32_t y, int32_t to, int32_t *at)
{
    int32_t from = part_near(x, y, 64, -1), via[64], queue[64], head = 0, tail = 0;
    if (from < 0 || from >= 64 || to < 0 || to >= 64)
        return 0;
    if (from == to) {
        at[0] = x, at[1] = y;
        return 1;
    }
    for (int i = 0; i < 64; i++)
        via[i] = -2;
    via[from] = -1;
    queue[tail++] = from;
    while (head < tail && via[to] == -2) {
        int32_t a = queue[head++];
        for (int32_t k = 0; k < g_bridges; k++)
            for (int e = 0; e < 2; e++)
                if (g_bridge[k][e] == a && via[g_bridge[k][!e]] == -2) {
                    via[g_bridge[k][!e]] = k * 2 + e; /* (the bridge, entered at end e) */
                    queue[tail++] = g_bridge[k][!e];
                }
    }
    if (via[to] == -2)
        return 0;
#define BEFORE(pt) g_bridge[via[pt] / 2][via[pt] % 2] /* the part a part was reached from */
    int32_t pt = to;
    while (BEFORE(pt) != from)
        pt = BEFORE(pt);
#undef BEFORE
    int32_t step = via[pt];
    const int32_t *b = g_bridge[step / 2];
    int e = step % 2;
    at[0] = b[2 + e * 2], at[1] = b[3 + e * 2];
    if (crt_abs(at[0] - x) + crt_abs(at[1] - y) < 96)
        at[0] = b[2 + !e * 2], at[1] = b[3 + !e * 2];
    return 1;
}

/* until it knows of an enemy, the Recon units go to the other start positions in turn
 * (every player sees the start tiles on the map), then to points spread over the map, in hops of at most 600 pixels every 300
 * ticks (the units' own paths fall short over long distances); the next start once one is
 * near, or after 6000 ticks. Once an attack wave is due, the whole army hunts so too (its
 * idle units): the attack (the AI's strike task) needs an enemy in sight */
static void scout(int32_t p, uint32_t now)
{
    struct Planner *pl = &g_plan[p];
    if (now < pl->scout_next)
        return;
    pl->scout_next = now + 300;
    if (knows_enemy(p))
        return;
    if (g_cells)
        reach_update(p);
    /* the targets in turn: the other start positions, then (enemies may be anywhere once their
     * bases are gone) nine points spread over the map */
    int32_t players = I(int32_t, 0x1b1f), n = players + 9;
    if ((int32_t)(pl->scout_target % (uint32_t)n) == p)
        pl->scout_target++;
    int32_t q = (int32_t)(pl->scout_target % (uint32_t)n), tx, ty, near = 0;
    if (q < players) {
        tx = START_X(q), ty = START_Y(q);
    } else { /* (the map's size in pixels at iso+0xd6f1, +0xd6f5, its left and top edge at
              * minus iso+0xd709, +0xd71e): at a fifth, a half and four fifths each way */
        int32_t k = q - players;
        tx = I(int32_t, 0xd6f1) * (2 + k % 3 * 3) / 10 - I(int32_t, 0xd709);
        ty = I(int32_t, 0xd6f5) * (2 + k / 3 * 3) / 10 - I(int32_t, 0xd71e);
    }
    for (int i = 0; i < I(int, ISO_UNIT_COUNT); i++) {
        uint32_t v = IP(uint32_t *, ISO_UNIT_LIST)[i];
        uint8_t *u = (int16_t)v ? iso_unit((int)(v & 0xffff)) : NULL;
        if (!u || P(uint8_t, u, U_PLAYER) != p || P(int32_t, u, U_ID_TYPE) >= 0x40 ||
            (P(int32_t, u, U_ID_TYPE) >> 2 != RECON_UNIT && (!pl->hunt || P(uint8_t, u, 0x147))))
            continue;
        int32_t x = P(int16_t, u, U_X), y = P(int16_t, u, U_Y), d = crt_abs(tx - x) + crt_abs(ty - y), at[2];
        if (d < 300)
            near = 1;
        if (!g_cells) {
            at[0] = tx, at[1] = ty;
        } else if (!way_point(x, y, part_near(tx, ty, 128, -1), at)) {
            near = 1; /* (no way there yet: the next start) */
            continue;
        } else if (at[0] == x && at[1] == y) {
            at[0] = tx, at[1] = ty;
        }
        d = crt_abs(at[0] - x) + crt_abs(at[1] - y);
        int32_t f = d > 600 ? 600 : d;
        if (d)
            unit_move_to(v & 0xffff, x + (at[0] - x) * f / d, (uint32_t)(y + (at[1] - y) * f / d), 0);
    }
    if (near || now - pl->scout_since > 6000)
        pl->scout_target++, pl->scout_since = now;
}


#define AI_SQUAD(s, off) P(int32_t, GP(uint8_t *, 0x1018b608), (s) * 0x130 + (off))
#define AI_TARGET(t, off) P(int32_t, GP(uint8_t *, 0x1018b610), (t) * 0x120 + (off))

/* the attack wave on its way: the units' own attack chase gives up after the first leg of a
 * long way (a bridge, or simply far), so while the AI's strike task (type 0x10) attacks
 * (step 6), its squad's idle units more than 600 pixels from the target go there in hops of
 * at most 600 pixels, across the bridges as the scouts do; near it, their attack goes on */
static void march(int32_t p, uint32_t now)
{
    struct Planner *pl = &g_plan[p];
    if (now < pl->march_next)
        return;
    pl->march_next = now + 300;
    for (int32_t t = ai_list_first(p, 7); t != -1; t = task_next(t)) {
        if (AI_TASK(t, 0x30) != 0x10 || AI_TASK(t, 0x2c) != 6 || AI_TASK(t, 0x44) == -1 || AI_TASK(t, 0x38) == -1)
            continue;
        uint8_t *e = AI_TARGET(AI_TASK(t, 0x44), 0x20) ? iso_unit(AI_TARGET(AI_TASK(t, 0x44), 0x20)) : NULL;
        if (!e)
            continue;
        int32_t tx = P(int16_t, e, U_X), ty = P(int16_t, e, U_Y), to = g_cells ? part_near(tx, ty, 128, -1) : -1;
        if (g_cells)
            reach_update(p);
        for (int32_t k = AI_SQUAD(AI_TASK(t, 0x38), 0x24); k != -1; k = target_next(p, k)) {
            uint32_t id = (uint32_t)AI_TARGET(k, 0x20);
            uint8_t *u = id ? iso_unit((int)id) : NULL;
            if (!u || P(uint8_t, u, 0x147) || P(int32_t, u, U_ID_TYPE) >= 0x40)
                continue;
            int32_t x = P(int16_t, u, U_X), y = P(int16_t, u, U_Y), at[2] = {tx, ty};
            if (crt_abs(tx - x) + crt_abs(ty - y) <= 600)
                continue;
            if (g_cells && (!way_point(x, y, to, at) || (at[0] == x && at[1] == y)))
                at[0] = tx, at[1] = ty;
            int32_t d = crt_abs(at[0] - x) + crt_abs(at[1] - y), f = d > 600 ? 600 : d;
            if (d)
                unit_move_to(id, x + (at[0] - x) * f / d, (uint32_t)(y + (at[1] - y) * f / d), 0);
        }
    }
}

/* a computer player's turn (with its rules): the base and economy first, in the order of the
 * plan; units when nothing it waits for needs the money; an attack on the enemy's Main
 * Plant when the army is large enough, larger each time, or after a while in any case */
#define ECON(row, off) P(uint32_t, PP(uint8_t *, IP(uint8_t *, 0x18ec), 0), (off) + P(int32_t, IP(uint8_t *, 0x18ec), 0x2c) * (row) * 4)

/* an upgrade of one of the player's structures of `kind` (level 1, not being changed) when
 * it can pay for it and keep `reserve` materials and `men_left` men besides: asked for
 * (ai_upgrade_unit, as the game's own computer players do), 1. One every 600 ticks at most */
static int upgrade(int32_t p, int32_t kind, uint32_t side, int32_t reserve, int32_t men_left)
{
    struct Planner *pl = &g_plan[p];
    uint32_t now = I(uint32_t, 0x17dd);
    if (now < pl->upgrade_next || !can_repair((uint8_t)(kind * 4), (uint8_t)p))
        return 0;
    int32_t men = (int32_t)ECON(kind * 4 + (int32_t)side, 0x28), mat = (int32_t)ECON(kind * 4 + (int32_t)side, 0x2c);
    if (MEN(p) < men + men_left || REFINED(p) < mat + reserve)
        return 0;
    for (int i = 0; i < I(int, ISO_UNIT_COUNT); i++) {
        uint32_t v = IP(uint32_t *, ISO_UNIT_LIST)[i];
        uint8_t *u = (int16_t)v ? iso_unit((int)(v & 0xffff)) : NULL;
        if (!u || P(uint8_t, u, U_PLAYER) != p || P(int32_t, u, U_ID_TYPE) >> 2 != kind || P(uint8_t, u, 0x30) != 1 ||
            (P(uint32_t, u, 0x3e) >> 8 & 1) || unit_being_built(v & 0xffff))
            continue;
        ai_upgrade_unit(v & 0xffff);
        pl->upgrade_next = now + 600;
        return 1;
    }
    return 0;
}

/* a computer player without a Main Plant, Headquarters or Refinery, and without the
 * materials for a new Main Plant, has no way back: after a while (time for its last units
 * to turn the game) it gives up. Its units warp out as a player's do who leaves a network
 * game (net_in_defeat, here and on the others); the last one gone, the game counts it
 * beaten as ever (player_check_lost) */
#define GIVE_UP_AFTER 3000 /* ticks */
static int beaten(int32_t p, uint32_t side, uint32_t now)
{
    struct Planner *pl = &g_plan[p];
    if (pl->gave_up)
        return 1;
    if (count(p, MAIN_PLANT, NULL) || count(p, HEADQUARTERS, NULL) || count(p, REFINERY, NULL) ||
        REFINED(p) >= kind_cost_materials((uint32_t)(MAIN_PLANT * 4) + side)) {
        pl->beaten_since = 0;
        return 0;
    }
    if (!pl->beaten_since)
        pl->beaten_since = now ? now : 1;
    if (now - pl->beaten_since < GIVE_UP_AFTER)
        return 0;
    pl->gave_up = 1;
    char text[0x60];
    crt_sprintf(text, "%s gives up.", (const char *)(g_iso + p * ISO_PLAYER_SIZE + 0x1b6d));
    status_text(text, 0);
    uint8_t m[10] = {0};
    P(uint32_t, m, 0) = now;
    m[4] = 0; /* (warping out) */
    P(uint32_t, m, 5) = (uint32_t)p;
    net_send_defeat((uint32_t)p, 0, 0);
    net_in_defeat(g_iso, 0, m);
    return 1;
}

/* a test aid: $DOMINION_SKIRMISH_LOG=<file> gets a line per computer player every 500 ticks:
 * the tick, the player, its materials, men, its most used power grid (percent),
 * its army, each kind of structure it has (kind:count, "^n" of them upgraded, "+n" being
 * built), then the kinds of its building requests waiting (the first 12) */
static int32_t grid_use(int32_t p);

static void plan_log(int32_t p, uint32_t now)
{
    static PlatFile log;
    static int tried;
    static uint32_t last[8];
    if (!tried) {
        char path[260];
        tried = 1;
        if (plat_getenv("DOMINION_SKIRMISH_LOG", path, sizeof path))
            log = plat_file_open(path, PLAT_WRITE | PLAT_SHARE_READ, PLAT_CREATE_ALWAYS);
    }
    if (!log || now / 500 == last[p] / 500)
        return;
    last[p] = now;
    int32_t have[42] = {0}, building[42] = {0}, up[42] = {0};
    for (int i = 0; i < I(int, ISO_UNIT_COUNT); i++) {
        uint32_t v = IP(uint32_t *, ISO_UNIT_LIST)[i];
        uint8_t *u = (int16_t)v ? iso_unit((int)(v & 0xffff)) : NULL;
        int32_t k = u ? P(int32_t, u, U_ID_TYPE) >> 2 : -1;
        if (!u || P(uint8_t, u, U_PLAYER) != p || k < 15 || k >= 42)
            continue;
        have[k]++;
        building[k] += unit_being_built(v & 0xffff) != 0;
        up[k] += P(uint8_t, u, 0x30) > 1;
    }
    char line[640];
    int n = crt_sprintf(line, "%u p%d mat %d men %d pow %d army %d |", now, p, REFINED(p), MEN(p), grid_use(p),
                        count(p, -1, NULL));
    for (int k = 15; k < 42; k++)
        if (have[k]) {
            n += crt_sprintf(line + n, " %d:%d", k, have[k]);
            if (up[k])
                n += crt_sprintf(line + n, "^%d", up[k]);
            if (building[k])
                n += crt_sprintf(line + n, "+%d", building[k]);
        }
    n += crt_sprintf(line + n, " | requests");
    int r = 0;
    for (int32_t t = ai_list_first(p, 8); t != -1 && r < 12; t = task_next(t), r++)
        n += crt_sprintf(line + n, " %d", AI_TASK(t, 0x4c));
    line[n++] = '\n';
    uint32_t done;
    plat_file_write(log, line, (uint32_t)n, &done);
}

/* the computer players' levels (lobby: Easy, Normal, Hard). No level gets more materials or
 * men than a player does: they differ in how fast they decide, how far they build up and
 * how they attack */
static const struct Level {
    uint32_t think;               /* the base and economy: every n-th of its turns */
    int32_t colonies;             /* the Colonies it grows to (men: 100 each at most) */
    int32_t power_used;           /* more power above this use of a grid (percent) */
    int32_t refineries, towers;   /* at most */
    int32_t army;                 /* its units at most */
    int32_t factory_upgrades;     /* the factories' upgrades (the Level 2 units) */
    uint32_t first_attack, attack_gap, all_out; /* ticks: the first wave, between waves, any army */
    int32_t wave, wave_step, wave_max; /* the first wave's size, its growth, the largest */
} g_levels[4] = {
    {2, 6, 30, 4, 2, 40, 1, 9000, 4000, 18000, 8, 4, 30},    /* (none: as Normal) */
    {5, 3, 40, 2, 0, 16, 0, 15000, 7000, 30000, 5, 2, 12},   /* Easy */
    {2, 6, 30, 4, 2, 40, 1, 9000, 4000, 18000, 8, 4, 30},    /* Normal */
    {1, 7, 25, 6, 3, 60, 1, 9000, 3500, 18000, 8, 5, 45},    /* Hard */
};
static uint8_t g_level[8]; /* each player's: 1 Easy, 2 Normal, 3 Hard */

/* the men a unit or structure of `kind` costs (the economy table's first value) */
static int32_t men_cost(int32_t kind, uint32_t side) { return (int32_t)ECON(kind * 4 + (int32_t)side, 0); }

/* the most used power grid among the player's structures that use power (refineries and
 * Colonies yield less as it fills, factories stop when it is overloaded), in percent */
static int32_t grid_use(int32_t p)
{
    int32_t most = 0;
    for (int i = 0; i < I(int, ISO_UNIT_COUNT); i++) {
        uint32_t v = IP(uint32_t *, ISO_UNIT_LIST)[i];
        uint8_t *u = (int16_t)v ? iso_unit((int)(v & 0xffff)) : NULL;
        if (!u || P(uint8_t, u, U_PLAYER) != p || P(int32_t, u, U_ID_TYPE) < 0x40 || P(int32_t, u, U_ID_TYPE) >= 0x88 ||
            !ECON(P(int32_t, u, U_ID_TYPE), 0x24) || P(int16_t, u, U_POWER) < 0 || unit_being_built(v & 0xffff))
            continue;
        int32_t used = power_percent((int16_t)(v & 0xffff));
        if (used > most)
            most = used;
    }
    return most;
}

/* the player's building requests (the AI's list 8: +0x4c the kind, +0x48 the new unit once
 * built; one being built is in a build slot, +0x13b-+0x147). The AI keeps back the men and
 * materials of the dearest one, and while one comes first that can't start it starts none
 * (ai_build_turn). Its own tasks ask for units too (the reserves, the squads). So the planner asks for one unit at a time and for each structure
 * once, and any request that has waited 3000 ticks, or is for something the player can no
 * longer build, is dropped (and the reserve worked out again) */
#define REQ_WAIT 3000
static uint32_t g_req_since[2000]; /* per task: when its request was first seen (0: not) */

static int pending(int32_t p, int32_t kind) /* kind -1: any unit */
{
    for (int32_t t = ai_list_first(p, 8); t != -1; t = task_next(t))
        if (kind == -1 ? AI_TASK(t, 0x4c) < 0x10 : AI_TASK(t, 0x4c) == kind)
            return 1;
    return 0;
}

static void requests_prune(int32_t p, uint32_t side, uint32_t now)
{
    int dropped = 0;
    for (int32_t t = ai_list_first(p, 8), next; t != -1; t = next) {
        next = task_next(t);
        if (t < 0 || t >= 2000)
            continue;
        if (!g_req_since[t])
            g_req_since[t] = now ? now : 1;
        int32_t kind = AI_TASK(t, 0x4c), building = 0;
        for (int i = 0; i < 4; i++) /* (in a build slot: being built) */
            building |= P(int32_t, AI + p * 0x143, 0x13b + i * 4) == t;
        if (!building && AI_TASK(t, 0x48) == -1 && (now - g_req_since[t] > REQ_WAIT || !can_build(p, kind, side, 0))) {
            g_req_since[t] = 0;
            task_finish(t);
            dropped = 1;
        }
    }
    for (int32_t t = 0; t < 2000; t++) /* (finished elsewhere: built, or taken back) */
        if (g_req_since[t] && !(AI_TASK(t, 0) && AI_TASK(t, 0x34) == 8))
            g_req_since[t] = 0;
    if (dropped)
        ai_build_done(p);
}

static void skirmish_turn(int32_t p)
{
    /* the plan: each kind up to its count, in this order (more Colonies, power, refineries
     * and towers by the level, below) */
    static const int32_t plan[][2] = {{POWER, 1},     {COLONY, 1},     {REFINERY, 1},   {COLONY, 2},     {HEADQUARTERS, 1},
                                      {REFINERY, 2},  {BRIDGE, 0},     {REFINERY, 3},   {WEAPON, 1},     {CHASSIS, 1},
                                      {POWER, 2},     {COLONY, 3},     {REFINERY, 4},   {PROPULSION, 1}, {ARMOR, 1},
                                      {SEMICONDUCTOR, 1}, {COLONY, 4}, {CANNON_TOWER, 2}, {REFINERY, 6}, {ROCKET_TOWER, 1},
                                      {COLONY, 8}};
    /* (not the special units, kinds 8, 13 and 14: X-Tech and its kin, the transports) */
    static const int32_t mix[] = {0, 1, 2, 6, 10, 12, 7, 9, 11, 0, 1, 10};
    struct Planner *pl = &g_plan[p];
    const struct Level *L = &g_levels[g_level[p] & 3];
    uint32_t side = P(uint8_t, AI + p * 0x143, 0xd), now = I(uint32_t, 0x17dd);
    int32_t base[2] = {START_X(p), START_Y(p)};
    int busy = 0;
    plan_log(p, now);
    if (beaten(p, side, now))
        return;
    pl->turn++;
    requests_prune(p, side, now);
    scout(p, now);
    march(p, now);
    if (pl->turn % L->think)
        return;
    if (!count(p, MAIN_PLANT, base)) {
        int32_t at[2];
        if (main_plant_site(p, side, at))
            act(p, BUILD_STRUCTURE_AT, 1, MAIN_PLANT, at[0], at[1]);
        return;
    }
    /* a refinery's and a Colony's yield falls with their grid's use (building_output): more
     * power when a grid is used beyond the level's share; an upgrade first (six times the
     * power for four times the men of a new plant) */
    int32_t used = grid_use(p), colonies = count(p, COLONY, NULL), want_men = 0, want_mat = 0;
    if (used > L->power_used && count(p, POWER, NULL) < 8)
        busy = upgrade(p, POWER, side, 0, 10) || want(p, POWER, side, base, 0);
    /* men are what units are short of: every Colony upgraded (four times the men) as soon as
     * it can be paid for */
    if (!busy && colonies >= 2)
        busy = upgrade(p, COLONY, side, 300, 0);
    for (unsigned k = 0; k < sizeof plan / sizeof plan[0] && !busy; k++) {
        int32_t kind = plan[k][0], n = plan[k][1];
        if (kind == COLONY && n > L->colonies)
            n = L->colonies;
        if (kind == REFINERY && n > L->refineries)
            n = L->refineries;
        if ((kind == CANNON_TOWER || kind == ROCKET_TOWER) && n > L->towers - (kind == ROCKET_TOWER) * 2)
            n = L->towers - (kind == ROCKET_TOWER) * 2;
        if (kind != BRIDGE && count(p, kind, NULL) >= n)
            continue;
        if (kind == BRIDGE)
            busy = bridge_step(p, side, base);
        else
            busy = kind == REFINERY ? expand(p, side, base) : want(p, kind, side, base, 0);
        if (busy && kind != BRIDGE) /* (kept for it: the plan's next structure) */
            want_men = men_cost(kind, side), want_mat = kind_cost_materials((uint32_t)(kind * 4) + side);
    }
    /* the factories' upgrades (the Level 2 units of the mix), the Headquarters', then more
     * power, from materials left over (the plan may wait long for something: a refinery's
     * well, a bridge's place) */
    {
        static const int32_t ups[] = {WEAPON, CHASSIS, ARMOR, PROPULSION, HEADQUARTERS, POWER};
        int asked = 0;
        for (unsigned k = 0; k < sizeof ups / sizeof ups[0] && !asked; k++)
            if ((ups[k] != POWER || used > 10) && (ups[k] == HEADQUARTERS || ups[k] == POWER || L->factory_upgrades))
                asked = upgrade(p, ups[k], side, 1500, 60);
        busy |= asked;
    }
    int32_t army = count(p, -1, NULL);
    /* units with a refinery, with the materials and men the plan's next structure needs left
     * over; the next of the mix that the men left pay for (soldiers cost one) */
    if (count(p, REFINERY, NULL) && REFINED(p) >= want_mat + 800 && army < L->army) {
        int32_t spare = MEN(p) - want_men, money = REFINED(p) - want_mat;
        if (!count(p, RECON_UNIT, NULL) && can_build(p, RECON_UNIT, side, 0) && spare >= men_cost(RECON_UNIT, side))
            act(p, BUILD_UNIT, RECON_UNIT, 0, 0, 0);
        for (unsigned k = 0; k < sizeof mix / sizeof mix[0]; k++) {
            int32_t u = mix[(pl->turn / L->think + k) % (sizeof mix / sizeof mix[0])];
            if (men_cost(u, side) <= spare && kind_cost_materials((uint32_t)(u * 4) + side) <= money && can_build(p, u, side, 0)) {
                act(p, BUILD_UNIT, u, 0, 0, 0);
                break;
            }
        }
    }
    if (!pl->wave)
        pl->wave = (uint32_t)L->wave, pl->attack_next = L->first_attack;
    if (now >= pl->attack_next && (army >= (int32_t)pl->wave || (now >= L->all_out && army >= 4))) {
        act(p, STRIKE, MAIN_PLANT, 0, 0, 0);
        pl->hunt = 1;
        if ((int32_t)pl->wave < L->wave_max)
            pl->wave += (uint32_t)L->wave_step;
        pl->attack_next = now + L->attack_gap;
    }
}

int32_t __cdecl skirmish_active(void) { return g_active; }

int32_t __cdecl skirmish_runs(int32_t p) { return g_net_ai >> (p & 7) & 1; }

int32_t __cdecl skirmish_net_ai(void) { return g_net_ai != 0; }

/* (network game, host) whether slot `s` is a computer player added in the lobby */
#define dp_num_players ((uint32_t(__cdecl *)(uint32_t))imp_DPGetNumPlayers)

static int net_computer(uint32_t s)
{
    return I(int32_t, 0x175) && I(int32_t, 0x148) ?
           ((int(__cdecl *)(uint32_t, uint32_t))imp_DPIsComputerPlayer)(I(uint32_t, 0x1816), s) : 0;
}

int32_t __cdecl skirmish_computers(void)
{
    int32_t n = 0;
    for (uint32_t s = 1; s <= 8; s++)
        n += net_computer(s) != 0;
    return n;
}

/* the humans in this network game, this one included (on the host: the session's players
 * less the computer players) */
int32_t __cdecl skirmish_humans(void)
{
    return (int32_t)dp_num_players(I(uint32_t, 0x1816)) - skirmish_computers();
}

/* (network game) the start kits are about to be placed: on the host, the computer players
 * added in the lobby (the slot is the player plus 1) */
void __cdecl skirmish_starts_begin(void)
{
    g_active = 0;
    g_net_ai = 0;
    for (int i = 0; i < 8; i++)
        g_plan[i] = (struct Planner){0};
    memset(g_req_since, 0, sizeof g_req_since);
    for (uint32_t s = 1; s <= 8; s++)
        if ((g_level[s - 1] = (uint8_t)net_computer(s)))
            g_net_ai |= (uint8_t)(1u << (s - 1));
    /* all of them before any unit is made: a unit's target record goes on the lists of the
     * computer players active when it is made (target_new) */
    for (int32_t p = 0; p < 8; p++) {
        if (!skirmish_runs(p))
            continue;
        if (!AI)
            ai_map_loaded();
        I(int32_t, p * ISO_PLAYER_SIZE + 0x1b69) = 2;
        ai_player_computer(p, I(uint8_t, p * ISO_PLAYER_SIZE + 0x1b9f), 0, -1);
    }
}

/* (network game) a computer player's start kit, as the host deals it (startpos.c): the
 * host's game makes it a computer player, its start kit its base, and gives it the rules */
void __cdecl skirmish_start_begin(int32_t p)
{
    if (!skirmish_runs(p))
        return;
    ai_command(2, p, 1); /* DEFBASE */
}

void __cdecl skirmish_start_end(int32_t p)
{
    if (!skirmish_runs(p))
        return;
    ai_set_base_squad(p, -1);
    skirmish_rules(p);
    g_active = 1;
}

void __cdecl skirmish_starts_done(void)
{
    if (!g_active)
        return;
    ground_parts();
    /* the AI's turns (iso+0xd837 ms apart): a network game has none, a single-player game
     * starts them every 30 ms (IsoInitAIProcess) */
    I(int32_t, 0xd837) = 0x1e;
    I(uint32_t, 0xd83b) = iso_time_ms();
}

void __cdecl skirmish_ai_turn(int32_t p)
{
    if (g_active)
        skirmish_turn(p);
}

void __cdecl skirmish_place_starts(void)
{
    char env[16];
    g_active = 0;
    g_net_ai = 0;
    memset(g_level, 0, sizeof g_level);
    for (int i = 0; i < 8; i++)
        g_plan[i] = (struct Planner){0};
    memset(g_req_since, 0, sizeof g_req_since);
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
    if (g_active)
        ground_parts();
    int32_t me = I(int32_t, ISO_LOCAL_PLAYER); /* (as net_start) */
    iso_reveal(START_X(me), START_Y(me), (uint32_t)me, 8, 0xffffffff, 0, 0);
    view_scroll_to(START_X(me), START_Y(me));
}

/* (multiplayer saves) the planners' state, saved with a network game and taken back when it
 * is resumed; the computer players are the slots this host runs again */
uint32_t __cdecl skirmish_state_size(void) { return sizeof g_plan; }
void __cdecl skirmish_state_get(void *out) { memcpy(out, g_plan, sizeof g_plan); }
void __cdecl skirmish_state_set(const void *in) { memcpy(g_plan, in, sizeof g_plan); }

/* a resumed match: which slots this host runs (as skirmish_starts_begin), the AI's tables
 * ready for the saved game's AI chunk */
void __cdecl skirmish_resume_begin(void)
{
    g_active = 0;
    g_net_ai = 0;
    for (int i = 0; i < 8; i++)
        g_plan[i] = (struct Planner){0};
    memset(g_req_since, 0, sizeof g_req_since);
    for (uint32_t s = 1; s <= 8; s++)
        if ((g_level[s - 1] = (uint8_t)net_computer(s)))
            g_net_ai |= (uint8_t)(1u << (s - 1));
    if (g_net_ai && !AI)
        ai_map_loaded();
}

/* the saved game loaded: its computer players go on (their rules and records came with
 * it); a player that was not one in the save (`saved`: a bit per player that was) is made
 * one now, as at a start but without a start kit */
void __cdecl skirmish_resume_end(uint8_t saved)
{
    for (int32_t p = 0; p < 8; p++) {
        if (!skirmish_runs(p))
            continue;
        I(int32_t, p * ISO_PLAYER_SIZE + 0x1b69) = 2;
        if (!(saved >> p & 1)) {
            if (!AI)
                ai_map_loaded();
            ai_player_computer(p, I(uint8_t, p * ISO_PLAYER_SIZE + 0x1b9f), 0, -1);
            ai_set_base_squad(p, -1);
            skirmish_rules(p);
        }
        g_active = 1;
    }
    skirmish_starts_done();
}
