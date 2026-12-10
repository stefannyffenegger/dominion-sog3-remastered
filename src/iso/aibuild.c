/* The game logic, 0x1005d140-0x1005e5e0: the AI's building requests and tasks (list 8)
 * and whether a player can afford something. */
#include "iso_core.h"
#include "bridgeadd.h"
#include "buildtick.h"
#include "aitasks.h"
#include "footprint.h"
#include "power.h"
#include "targets.h"
#include "engineexp.h"
#include "netrequest.h"
#include "aibase.h"
#include "sound.h"
#include "terrain.h"
#include "aibuild.h"
#include "unitinfo.h"
#include "ailists.h"
#include "debugtime.h"
#include "playerinfo.h"

/* not rewritten yet (names ours, provisional) */
#define player_men ((int32_t(__cdecl *)(int32_t))(void *)&player_count_1b9b)
#define player_materials ((int32_t(__cdecl *)(int32_t))(void *)&player_count_1b97)

#define AI GP(uint8_t *, 0x1018b604)
#define AI_SET(v_) GP_SET(uint8_t *, 0x1018b604, v_)
#define TASK_PRIO(t) P(uint32_t, GP(uint8_t *, 0x1018b600), (t) * 0x74 + 0x28)
#define TABLE_ROW_18EC(r) (IPA(int32_t *, 0x18ec, 0) + IP(int32_t *, 0x18ec)[0xb] * (r))
#define TASK(t, off) P(int32_t, GP(uint8_t *, 0x1018b600), (t) * 0x74 + (off))

/* 0x1005d140: a building request (a task of type `type` in list 8) for unit kind `kind` at
 * priority `prio`, made by task `by` (-1: none; its +0x38 is copied). Unless `again`, none
 * when `by` already has one for that kind. The task, or -1 */
int32_t __cdecl ai_request_unit(int32_t player, int32_t type, int32_t kind, uint32_t prio, int32_t by, int32_t again,
                                int32_t steps)
{
    if (!again)
        for (int32_t t = ai_list_first(player, 8); t != -1; t = task_next(t))
            if (TASK(t, 0x50) == by && TASK(t, 0x4c) == kind)
                return -1;
    int32_t t = task_new(player, type, 8, steps);
    if (t != -1) {
        TASK(t, 0x48) = -1;
        TASK(t, 0x4c) = kind;
        TASK(t, 0x50) = by;
        TASK(t, 0x54) = 0;
        TASK(t, 0x58) = 0;
        TASK_PRIO(t) = prio;
        if (by != -1)
            TASK(t, 0x38) = TASK(by, 0x38);
        TASK(t, 0x20) = 1;
    }
    char name[0x40];
    /* "ISSUE BUILD REQUEST (rec %i), Player %i, type %s, requested by order %i" */
    iso_debug_print(0x10, (const char *)ORIG_PTR(0x1013f5e0), t, player, unit_type_name(kind, name), by);
    ai_build_done(player);
    return t;
}

/* 0x1005d326: the player's building of unit kind `kind` is cancelled in each of its four
 * slots (+0x13f units, +0x147 personnel, +0x13b buildings, +0x143 infrastructure) whose task
 * builds that kind: the build stops (0x1009f266), the slot is emptied and the task finished,
 * or with `keep` only marked as not building (+0x48 -1). Kind 0xf in the unit slot also
 * lowers the task's +0x58. Returns 1 */
int32_t __cdecl task_type_done(int32_t player, int32_t kind, int32_t keep)
{
    uint8_t *p = AI + player * 0x143;
    static const int32_t slot[4] = {0x13f, 0x147, 0x13b, 0x143};
    static const uint32_t text[4] = {0x1013f62c, 0x1013f66c, 0x1013f6b0, 0x1013f6f0}; /* "CANCEL UNIT|PERSONNEL|BLDG|INFRASTRUCT BUILD REQUEST, ..." */
    int32_t task[4];
    for (int i = 0; i < 4; i++)
        task[i] = P(int32_t, p, slot[i]);
    for (int i = 0; i < 4; i++) {
        int32_t t = task[i];
        if (t == -1 || TASK(t, 0x4c) != kind)
            continue;
        char name[0x1c];
        iso_debug_print(0x10, (const char *)ORIG_PTR(text[i]), player, unit_type_name(kind, name), t);
        cancel_build(player, kind, P(uint8_t, p, 0xd));
        P(int32_t, p, slot[i]) = -1;
        if (i == 0 && kind == 0xf)
            TASK(t, 0x58)--;
        if (!keep)
            task_finish(t);
        else
            TASK(t, 0x48) = -1;
    }
    return 1;
}

/* 0x1005d663: the building requests task `by` made are dropped: through 0x1005d326 when
 * `by` is in one of the four slots (as the test is written: the slot's task, not the
 * request), otherwise finished. 0 on reaching a task out of range or unused */
int32_t __cdecl task_release(int32_t player, int32_t by)
{
    uint8_t *p = AI + player * 0x143;
    int32_t a = P(int32_t, p, 0x13f), b = P(int32_t, p, 0x13b), c = P(int32_t, p, 0x143), d = P(int32_t, p, 0x147);
    for (int32_t t = ai_list_first(player, 8); t != -1;) {
        if (t > 1999 || !TASK(t, 0))
            return 0;
        int32_t next = task_next(t);
        if (TASK(t, 0x50) == by) {
            if (a == by || b == by || d == by || c == by)
                task_type_done(player, TASK(t, 0x4c), 0);
            else
                task_finish(t);
        }
        t = next;
    }
    return 1;
}

/* tries the player's building tasks whose priority fits, in list order; 1 when one
 * went ahead. *found: one fitted */
static int try_tasks(int32_t player, uint32_t lo, uint32_t hi, int *found)
{
    int32_t t = ai_list_first(player, 8);
    while (t != -1) {
        int32_t next = task_next(t);
        if (TASK_PRIO(t) >= lo && TASK_PRIO(t) <= hi) {
            if (found)
                *found = 1;
            if (build_task_try(t))
                return 1;
        }
        t = next;
    }
    return 0;
}

/* 0x1005d7c1: the AI player's building turn: the building tasks of the four tab sets
 * whose building is gone are finished; then the waiting tasks are tried by priority:
 * 10, then 7-9, then 3-6, and only when none of those exists, 0-3. 1 when one went
 * ahead */
int32_t __cdecl ai_build_turn(int32_t player)
{
    uint8_t *p = AI + player * 0x143;
    int found = 0;
    ai_list_first(player, 8);
    static const int32_t slot[4] = {0x13f, 0x13b, 0x143, 0x147}, tabset[4] = {3, 0, 1, 2};
    for (int i = 0; i < 4; i++)
        if (P(int32_t, p, slot[i]) != -1 && IsoBuildingOnTabsetC(g_iso, player, tabset[i]) == -1) {
            task_finish(P(int32_t, p, slot[i]));
            P(int32_t, p, slot[i]) = -1;
        }
    if (try_tasks(player, 10, 10, &found) || try_tasks(player, 7, 9, &found) || try_tasks(player, 3, 6, &found))
        return 1;
    if (found)
        return 0;
    return try_tasks(player, 0, 3, NULL);
}

/* the slot (+0x143, +0x13b, +0x13f, +0x147) for a task of category 3-6 (+0x30), or 0 */
static int32_t *category_slot(uint8_t *p, int32_t category)
{
    switch (category) {
    case 3:
        return &P(int32_t, p, 0x143);
    case 4:
        return &P(int32_t, p, 0x13b);
    case 5:
        return &P(int32_t, p, 0x13f);
    case 6:
        return &P(int32_t, p, 0x147);
    }
    return NULL;
}

/* kinds 0x10-0x27, as the test is written */
static int is_unit_kind(uint32_t kind)
{
    return (kind & 0x3fffffff) >= 0x10 && (kind << 2) <= 0x9f;
}

/* 0x1005db67: building task `t` goes ahead when the player can afford it and its slot is
 * free: a kind it cannot build cancels that kind's building (units only); a structure waits
 * while +0x14b is set; a unit kind with a place to check (+0x54, +0x58) that fails there is
 * finished. When it starts (0x1009f224) it takes its slot. 1 when it started */
int32_t __cdecl build_task_try(int32_t t)
{
    int started = 0;
    int32_t player = TASK(t, 8);
    if (!ai_can_afford(player))
        return 0;
    uint8_t *p = AI + player * 0x143;
    uint32_t kind = (uint32_t)TASK(t, 0x4c);
    int32_t category = TASK(t, 0x30);
    uint32_t side = P(uint8_t, p, 0xd);
    int32_t *slot = category_slot(p, category);
    char name[0x40];
    if (!slot || *slot == -1) {
        if (!can_build((uint8_t)player, (int32_t)kind, side, 0)) {
            if (is_unit_kind(kind))
                task_type_done(player, (int32_t)kind, 0);
        } else if (TASK(t, 0x54) && TASK(t, 0x58)) {
            start_build(player, (int32_t)kind, side);
            started = 1;
        } else if (!is_unit_kind(kind)) {
            if (!P(int32_t, p, 0x14b)) {
                start_build(player, (int32_t)kind, side);
                started = 1;
            }
        } else if ((!TASK(t, 0x54) && !TASK(t, 0x58)) ||
                   build_spot_ok(player, (int32_t)kind, side, TASK(t, 0x54), TASK(t, 0x58))) {
            start_build(player, (int32_t)kind, side);
            started = 1;
        } else {
            task_finish(t);
            /* "Unable to find a build loc for struct %s type %i Player %i, request rec %i" */
            iso_debug_print(0x10, (const char *)ORIG_PTR(0x1013f738), unit_type_name((int32_t)kind, name), kind, player, t);
        }
    }
    if (started) {
        /* "INITIATING BUILD, Player %i, request rec %i, type %s" */
        iso_debug_print(0x10, (const char *)ORIG_PTR(0x1013f784), player, t, unit_type_name((int32_t)kind, name));
        if (slot)
            *slot = t;
    }
    return started;
}

/* 0x1005df77: building task `t` is done, its new unit's record at +0x48 (-1: none yet; then 0 is returned):
 * that goes to the requesting task's +0x48, the task leaves its slot and is finished, and
 * the player's wanted men and materials are worked out again. 1 */
int32_t __cdecl build_task_done(int32_t t)
{
    int32_t rec = TASK(t, 0x48);
    if (rec == -1)
        return 0;
    int32_t player = TASK(t, 8), by = TASK(t, 0x50);
    uint8_t *p = AI + player * 0x143;
    int32_t *slot = category_slot(p, TASK(t, 0x30));
    char name[0x40];
    /* "BUILD REQUEST FULFILLED, Player %i, order %i, new unit %s (rec %i)" */
    iso_debug_print(0x10, (const char *)ORIG_PTR(0x1013f7bc), player, t, unit_type_name(TASK(t, 0x4c), name), rec);
    if (by != -1)
        TASK(by, 0x48) = rec;
    if (slot && *slot == t)
        *slot = -1;
    task_finish(t);
    ai_build_done(player);
    return 1;
}

/* 0x1005e1c0: the men (+0x10a) and materials (+0x10e) the AI player wants to keep. Player 0
 * wants one man more (kept) */
void __cdecl ai_set_wanted(int32_t player, int32_t materials, int32_t men)
{
    if (player == 0)
        men++;
    P(int32_t, AI + player * 0x143, 0x10a) = men;
    P(int32_t, AI + player * 0x143, 0x10e) = materials;
}

/* 0x1005e21d: what the AI player wants to keep: the costs of its building requests (list 8)
 * and of the targets of its category 0xd tasks (list 7, table iso+0x18ec), a cost taken only
 * when neither part is lower than the one so far; nothing when +0xda or +0xd4 is 0 */
void __cdecl ai_build_done(int32_t player)
{
    int32_t men = 0, materials = 0;
    uint32_t side = P(uint8_t, AI + player * 0x143, 0xd);
    for (int32_t t = ai_list_first(player, 8); t != -1; t = task_next(t)) {
        int32_t kind = TASK(t, 0x4c), m = 0, mat = 0;
        if (kind >= 0) {
            m = kind_cost_men((uint32_t)(kind * 4) + side);
            mat = kind_cost_materials((uint32_t)(kind * 4) + side);
        }
        if (men <= m && materials <= mat) {
            materials = mat;
            men = m;
        }
    }
    for (int32_t t = ai_list_first(player, 7); t != -1; t = task_next(t)) {
        if (TASK(t, 0x30) != 0xd)
            continue;
        int32_t kind = P(int32_t, GP(uint8_t *, 0x1018b610), TASK(t, 0x4c) * 0x120 + 0x24), m = 0, mat = 0;
        if (kind >= 0) {
            int32_t *row = TABLE_ROW_18EC((uint32_t)(kind * 4) + side);
            mat = row[0xa];
            m = row[0xb];
        }
        if (men <= m && materials <= mat) {
            men = m;
            materials = mat;
        }
    }
    if (!P(int16_t, AI + player * 0x143, 0xda) || !P(int16_t, AI + player * 0x143, 0xd4)) {
        men = 0;
        materials = 0;
    }
    ai_set_wanted(player, materials, men);
}

/* 0x1005e4b6: whether the player has the men and materials its AI wants (+0x10a,
 * +0x10e) */
int32_t __cdecl ai_can_afford(int32_t player)
{
    uint8_t *p = AI + player * 0x143;
    if (P(int32_t, p, 0x10a) <= player_men(player) && P(int32_t, AI + player * 0x143, 0x10e) <= player_materials(player))
        return 1;
    return 0;
}

#define SQUAD(i, off) P(int32_t, GP(uint8_t *, 0x1018b608), (i) * 0x130 + (off))
#define TARGET(i, off) P(int32_t, GP(uint8_t *, 0x1018b610), (i) * 0x120 + (off))
#define PLAYER(p, type, off) P(type, GP(uint8_t *, 0x1018b604), (p) * 0x143 + (off))
/* the AI's build offsets: per side 0x2880 bytes, per build kind (from 0x10) 0x20, per target
 * kind 9 * 0x40; 8 points of two shorts */
#define OFFSET(side, kind, target, i, k)                                                                            \
    G(int16_t, 0x10181400 + (side) * 0x2880 + ((kind) - 0x10) * 0x20 + ((target) * 9 - 0x90) * 0x40 + (i) * 4 + (k) * 2)

/* 0x100a0403: whether a structure of kind `kind` and side `side` (type kind * 4 + side) may
 * be built by `player` at (x, y): a building with occupants (types 0x88-0x9f) as a bridge,
 * any other with the footprint test (needing power unless kind 0x14). Not reached by a
 * test. */
int32_t __cdecl build_spot_ok(uint32_t player, int32_t kind, int32_t side, int32_t x, uint32_t y)
{
    uint32_t type = (uint32_t)(kind * 4 + side);
    int32_t r;
    if (type < 0x88 || type > 0x9f)
        r = IsoCheckFootprintC(g_iso, type, x, y, kind != 0x14, player, 0, 1);
    else
        r = IsoCheckBridgeFootprint(g_iso, type, x, y, 1, player, 0, 1);
    return r > 0;
}

/* 0x1009e4f6, 0x1009e567: a unit's place, 0 without one. Not reached by a test. */
int32_t __cdecl unit_x(uint16_t id)
{
    uint8_t *u = id ? IPA(uint8_t *, ISO_UNITS, id) : NULL;
    return u ? P(int16_t, u, 0x52) : 0;
}
int32_t __cdecl unit_y(uint16_t id)
{
    uint8_t *u = id ? IPA(uint8_t *, ISO_UNITS, id) : NULL;
    return u ? P(int16_t, u, 0x54) : 0;
}

/* 0x100ddf63: ring `r` of the AI's search rings (0x10181328, 0x10 bytes each: +4 the
 * number of points, +8 the points of 8 bytes, +4/+6 their offsets). Not reached by a
 * test. */
uint8_t *__cdecl ring_entry(int32_t r) { return (uint8_t *)ORIG_PTR(0x10181328) + r * 0x10; }

/* 0x1007e029: the first of the 8 offsets for building `kind` near a target of kind `target`
 * (scaled by `scale`, the x87 way) from (x, y) where `player` may build: 1 and the point
 * in `out`, or 0. Not reached by a test. */
int32_t __cdecl build_spot_offset(uint8_t player, uint8_t side, int32_t x, int32_t y, uint32_t kind, uint16_t target,
                                  int16_t *out, double scale)
{
    for (int i = 0; i < 8; i++) {
        int32_t px = x + (int32_t)((long double)OFFSET(side, kind & 0xffff, target, i, 0) * scale);
        int32_t py = y + (int32_t)((long double)OFFSET(side, kind & 0xffff, target, i, 1) * scale);
        if (build_spot_ok(player, (int32_t)(kind & 0xffff), side, px, (uint32_t)py)) {
            out[0] = (int16_t)px;
            out[1] = (int16_t)py;
            return 1;
        }
    }
    return 0;
}

/* 0x1007daf0: a place for squad `squad`'s player to build `kind` (side +0xd): for kind
 * 0x17 (a refinery) beside a well that has oil (state 2, +0xc above 0) and power in reach;
 * otherwise near the squad's first five targets that are not walls, gates (0x84-0x87),
 * buildings with occupants or pads (100-0x67), skipping kind 0x14 when the squad has more
 * than one: along the ring picked by the first offset's distance / 64 + 1 (every point,
 * or about 32 of them for a bigger ring). 1 and the point in `out`, or 0. Not reached by a
 * test. */
int32_t __cdecl build_site_find(int32_t squad, uint16_t kind, int16_t *out)
{
    uint8_t player = (uint8_t)SQUAD(squad, 0x20);
    uint8_t side = PLAYER(player, uint8_t, 0xd);
    if (kind == 0x17) {
        for (int i = 0; i < 0x28; i++) {
            uint8_t *w = g_iso + i * 0x2b + 0x1097;
            if (!P(uint8_t, w, 0x14))
                continue;
            int wx = P(int32_t, w, 4), wy = P(int32_t, w, 8), a, b;
            if (P(uint8_t, w, 0x14) == 2 && P(int32_t, w, 0xc) > 0) {
                IsoVTilePos(g_iso, &wx, &wy, &a, &b);
                uint32_t uy = (uint32_t)wy;
                if (power_reachable(&wx, &uy, 0x5c, player)) {
                    out[0] = (int16_t)P(int32_t, w, 4);
                    out[1] = (int16_t)P(int32_t, w, 8);
                    return 1;
                }
            }
        }
        return 0;
    }
    int32_t k = SQUAD(squad, 0x24);
    uint16_t members = P(uint16_t, GP(uint8_t *, 0x1018b608), squad * 0x130 + 0x34);
    uint32_t tries = 0;
    while (k != -1 && TARGET(k, 0x20) && tries < 5) {
        uint32_t tk = (uint32_t)TARGET(k, 0x24) & 0xffff, t4 = tk * 4;
        uint16_t unit = (uint16_t)TARGET(k, 0x20);
        int32_t ux = unit_x(unit), uy = unit_y(unit);
        if ((t4 >= 0x40 && t4 <= 0x4f) || (t4 >= 0x84 && t4 <= 0x87) || (t4 >= 0x88 && t4 <= 0x9f) || (t4 >= 100 && t4 <= 0x67)) {
            k = target_next(player, k);
            continue;
        }
        if (tk == 0x14 && members > 1) {
            k = target_next(player, k);
            continue;
        }
        int16_t d = OFFSET(side, kind, tk, 0, 0);
        uint8_t *ring = ring_entry((int16_t)(d / 64 + 1));
        if (!ring)
            return 0;
        int32_t n = P(int32_t, ring, 4);
        volatile float step = 1.0f, f;
        if (n > 0x20)
            step = (float)n / G(float, 0x101130dc);
        for (f = 0.0f; f < (float)n; f = f + step) {
            int32_t i = (int32_t)f;
            int32_t px = P(int16_t, PP(uint8_t *, ring, 8), 4 + i * 8) + ux;
            int32_t py = P(int16_t, PP(uint8_t *, ring, 8), 6 + i * 8) + uy;
            if (build_spot_ok(player, kind, side, px, (uint32_t)py)) {
                out[0] = (int16_t)px;
                out[1] = (int16_t)py;
                return 1;
            }
        }
        tries++;
        k = target_next(player, k);
    }
    return 0;
}

/* 0x1009f112: a structure of kind `kind` and side `side` placed for `player` at (x, y)
 * (with `check`, only when its footprint allows: bridge test for buildings with
 * occupants); in a network game asked of the host. Reached by the structures test (the
 * state log places its power plant with it). */
void __cdecl build_place(uint32_t player, int32_t kind, int32_t side, int32_t x, uint32_t y, int32_t check)
{
    uint32_t type = (uint32_t)(kind * 4 + side);
    if (check) {
        int32_t r = (type < 0x88 || type > 0x9f) ? IsoCheckFootprintC(g_iso, type, x, y, 1, player, 0, 1)
                                                 : (int32_t)IsoCheckBridgeFootprint(g_iso, type, x, y, 1, player, 0, 1);
        if (!r)
            return;
    }
    /* (ours) a bridge runs the way its footprint test finds; the original passes no
     * direction, so the AI's bridge would get no length (see HIDDEN_AND_UNUSED.md) */
    int32_t dir = 0;
    if (type >= 0x88 && type <= 0x9f) {
        int32_t quiet = I(int32_t, 0x16c);
        I(int32_t, 0x16c) = 1;
        if (!IsoCheckBridgeFootprint(g_iso, type, x, y, 0, player, &dir, 1) || dir < 0)
            dir = 0;
        I(int32_t, 0x16c) = quiet;
    }
    if (!I(int32_t, 0x175))
        IsoAddUnitC(g_iso, player, type, (uint32_t)side, x, y, (uint32_t)dir, 0, 1, 1);
    else
        IsoRequestAddUnit(g_iso, player, (uint8_t)type, (uint8_t)side, (uint32_t)x, y, (uint8_t)dir, 1, 0, 1);
}

/* 0x10092504: a place for build task `t` to put `kind`: from its squad (+0x38, the player's
 * +0x117 when none; noted). An empty squad looks from its first target (or the +0x129
 * squad's, or the player's list 0): only when that target's sector has no key terrain of
 * kind 2 near (the original then uses sector -1's place: kept) the first offset for a
 * target of kind 0x21 (scale 1) is taken. A squad with units searches around its targets
 * (`build_site_find`). The point in +0x54/+0x58: 1; else 0. Not reached by a test. */
int32_t __cdecl build_site_choose(int32_t t, uint32_t kind)
{
    int32_t player = TASK(t, 8);
    uint8_t side = PLAYER(player, uint8_t, 0xd);
    int32_t squad = TASK(t, 0x38);
    int16_t pt[2];
    int32_t x, y;
    if (squad == -1)
        TASK(t, 0x38) = squad = PLAYER(player, int16_t, 0xc + 0x117);
    if (!P(int16_t, GP(uint8_t *, 0x1018b608), squad * 0x130 + 0x34)) {
        int32_t k = SQUAD(squad, 0x24);
        if (k == -1) {
            squad = PLAYER(player, int16_t, 0xc + 0x129);
            k = SQUAD(squad, 0x24);
            if (k == -1)
                k = ai_list_first(player, 0);
        }
        int32_t sector = TARGET(k, 0x20) ? P(int16_t, IPA(uint8_t *, ISO_UNITS, TARGET(k, 0x20)), 0x1a1) : -1;
        sector = sector > -1 ? (int32_t)kt_nearest((uint32_t)sector, 2, 0) : -1;
        if (sector > -1)
            return 0;
        IsoGetSectorCoordinates(g_iso, sector, &x, &y);
        if (!build_spot_offset((uint8_t)player, side, x, y, kind, 0x21, pt, 1.0))
            return 0;
        x = pt[0];
        y = pt[1];
        TASK(t, 0x54) = x;
        TASK(t, 0x58) = y;
    } else {
        if (!build_site_find(TASK(t, 0x38), (uint16_t)kind, pt))
            return 0;
        x = pt[0];
        y = pt[1];
    }
    TASK(t, 0x54) = x;
    TASK(t, 0x58) = y;
    return 1;
}

/* 0x10092818: build task `t` places `kind` at its point (+0x54/+0x58), choosing one first
 * when it has none; where it cannot, the player drops the build (`task_type_done`). A
 * refinery clears the player's +0x14b. Not reached by a test. */
void __cdecl build_place_step(int32_t t, uint32_t kind)
{
    uint32_t player = (uint32_t)TASK(t, 8);
    uint8_t side = PLAYER(player, uint8_t, 0xd);
    int32_t x = TASK(t, 0x54);
    uint32_t y = (uint32_t)TASK(t, 0x58);
    if (!x && !y) {
        if (!build_site_choose(t, kind)) {
            task_type_done((int32_t)player, (int32_t)kind, 0);
            return;
        }
        x = TASK(t, 0x54);
        y = (uint32_t)TASK(t, 0x58);
        if (!build_spot_ok(player, (int32_t)kind, side, x, y)) {
            task_type_done((int32_t)player, (int32_t)kind, 0);
            return;
        }
        /* (ours) the original returns here: this step runs once per finished building, so a
         * building whose site had to be chosen was never placed. No mission builds without a
         * site (ACTN_BUILD_STRUCTURE_TYPE); skirmish does. See HIDDEN_AND_UNUSED.md */
    }
    if (!build_spot_ok(player, (int32_t)kind, side, x, y)) {
        task_type_done((int32_t)player, (int32_t)kind, 0);
        return;
    }
    build_place(player, (int32_t)kind, side, x, y, 0);
    if (kind == 0x17)
        PLAYER(player, int32_t, 0xc + 0x13f) = 0;
}

/* 0x10092379: the player's build of `kind` starts with its build task: +0x143 for walls,
 * gates, buildings with occupants and kind 0x19, else +0x13b; the task's squad becomes the
 * base squad and the structure is placed. Not reached by a test. */
void __cdecl building_place_start(uint32_t player, int32_t kind)
{
    uint32_t p = (uint32_t)kind, t4 = p << 2, q = p & 0x3fffffff;
    int ordinary = (q < 0x10 || t4 > 0x4f) && (q < 0x21 || t4 > 0x87) && (q < 0x10 || t4 > 0x43) && (q < 0x22 || t4 > 0x9f) &&
                   (q < 0x19 || q > 0x19);
    int32_t t = PLAYER(player, int32_t, ordinary ? 0x13b : 0x143);
    if (t == -1)
        return;
    ai_set_base_squad((int32_t)player, TASK(t, 0x38));
    build_place_step(t, p);
}
