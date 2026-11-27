/* The game logic, 0x1005d140-0x1005e5e0: the AI's building requests and tasks (list 8)
 * and whether a player can afford something. */
#include "iso_core.h"
#include "aitasks.h"
#include "aibuild.h"
#include "unitinfo.h"

/* not rewritten yet (names ours, provisional) */
#define cancel_build ORIG(void(__cdecl *)(int32_t, int32_t, uint32_t), 0x1009f266)
#define can_build ORIG(int(__cdecl *)(int32_t, int32_t, uint32_t, int), 0x1009e9a3)
#define start_build ORIG(void(__cdecl *)(int32_t, int32_t, uint32_t), 0x1009f224)
#define build_spot_ok ORIG(int(__cdecl *)(int32_t, int32_t, uint32_t, int32_t, int32_t), 0x100a0403)
#define kind_cost_men ORIG(int32_t(__cdecl *)(uint32_t), 0x1009da9a)
#define kind_cost_materials ORIG(int32_t(__cdecl *)(uint32_t), 0x1009d9cd)
#define debug_print ORIG(int32_t(__cdecl *)(int32_t, const char *, ...), 0x10095e98)
#define IsoBuildingOnTabset ORIG(int32_t(__cdecl *)(uint8_t *, int32_t, int32_t), 0x100a5bf4)
#define ai_list_first ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x100e2ee5)
#define player_men ORIG(int32_t(__cdecl *)(int32_t), 0x100a0285)
#define player_materials ORIG(int32_t(__cdecl *)(int32_t), 0x100a02b6)

#define AI G(uint8_t *, 0x1018b604)
#define TASK_PRIO(t) P(uint32_t, G(uint8_t *, 0x1018b600), (t) * 0x74 + 0x28)
#define TABLE_ROW_18EC(r) (*I(int32_t **, 0x18ec) + I(int32_t *, 0x18ec)[0xb] * (r))
#define TASK(t, off) P(int32_t, G(uint8_t *, 0x1018b600), (t) * 0x74 + (off))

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
    debug_print(0x10, (const char *)ORIG_PTR(0x1013f5e0), t, player, unit_type_name(kind, name), by);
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
        debug_print(0x10, (const char *)ORIG_PTR(text[i]), player, unit_type_name(kind, name), t);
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
        if (P(int32_t, p, slot[i]) != -1 && IsoBuildingOnTabset(g_iso, player, tabset[i]) == -1) {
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
            debug_print(0x10, (const char *)ORIG_PTR(0x1013f738), unit_type_name((int32_t)kind, name), kind, player, t);
        }
    }
    if (started) {
        /* "INITIATING BUILD, Player %i, request rec %i, type %s" */
        debug_print(0x10, (const char *)ORIG_PTR(0x1013f784), player, t, unit_type_name((int32_t)kind, name));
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
    debug_print(0x10, (const char *)ORIG_PTR(0x1013f7bc), player, t, unit_type_name(TASK(t, 0x4c), name), rec);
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
        int32_t kind = P(int32_t, G(uint8_t *, 0x1018b610), TASK(t, 0x4c) * 0x120 + 0x24), m = 0, mat = 0;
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
