/* The game logic, 0x10091a42-0x1009350e: the AI's build wishes, its squads by kind, a new
 * squad, the base squad, the base's building list, rebuilding lost buildings, sending a
 * unit to its base, and the squad review. */
#include "iso_core.h"
#include "playerinfo.h"
#include "unitinfo.h"
#include "aibuild.h"
#include "debugtime.h"
#include "rendezvous.h"
#include "sound.h"
#include "aibase.h"

#define AI G(uint8_t *, 0x1018b604)
#define TASKS G(uint8_t *, 0x1018b600)
#define SQUADS G(uint8_t *, 0x1018b608)
#define TARGETS G(uint8_t *, 0x1018b610)
#define BUILD_LIST ((const uint8_t *)ORIG_PTR(0x10152418)) /* per race 0x90 bytes: 18 x {kind, count} */

#define ai_list_first ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x100e2ee5)
#define squad_next ORIG(int32_t(__cdecl *)(int32_t), 0x100c038c)
#define squad_new ORIG(int32_t(__cdecl *)(int32_t, int, int, int), 0x100c0462)
#define ai_squads_changed ORIG(void(__cdecl *)(int32_t, int), 0x100e48de)
#define target_next ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x1007223b)
#define task_new_rebuild ORIG(void(__cdecl *)(int32_t, int32_t, int32_t, int), 0x100616d4)
#define ai_reserve ORIG(void(__cdecl *)(int32_t, int32_t, int32_t), 0x1005e1c0)
#define ai_request_unit ORIG(void(__cdecl *)(int32_t, int, int, int, int32_t, int, int), 0x1005d140)

/* moves the excess of wish i over the base squad's limit (+0x38 + i*2) on to wishes a and b
 * (times ma, mb; -1 for none), unless kind i can be built */
static void spill(int32_t *w, const int32_t *buildable, const uint8_t *squad, int i, int a, int ma, int b, int mb)
{
    int32_t e = (int32_t)((uint32_t)w[i] - P(uint16_t, squad, 0x38 + i * 2));
    if (e <= 0 || buildable[i])
        return;
    if (a >= 0)
        w[a] += e * ma;
    if (b >= 0)
        w[b] += e * mb;
    w[i] -= e;
}

/* 0x10091a42: the player's 16 build wishes for unit `kind` (a unit id, despite the name:
 * from table 0x10151018 by its type's row and the player's tech tier, +0x1baa / 13, at most
 * 1). A wish above the base squad's limit that cannot be built moves on to cheaper kinds;
 * with `no_check` none counts as buildable. `w` is returned */
int32_t *__cdecl ai_build_wishes(int32_t player, uint32_t kind, int32_t *w, int32_t no_check)
{
    int32_t row = unit_type(kind);
    uint32_t tier = I(uint8_t, player * 0x1461 + 0x1baa) / 13u;
    if (tier > 1)
        tier = 1;
    const int32_t *src = (const int32_t *)ORIG_PTR(0x10151018 + tier * 0x40 + G(int32_t, 0x10150d88 + row * 4) * 0x100);
    for (int k = 0; k < 16; k++)
        w[k] = src[k];
    int32_t buildable[16];
    for (int k = 0; k < 16; k++)
        buildable[k] = no_check ? 0 : can_build(player, k, P(uint8_t, AI + player * 0x143, 0xd), 1);
    const uint8_t *sq = SQUADS + P(int16_t, AI + player * 0x143, 0x135) * 0x130;
    spill(w, buildable, sq, 14, -1, 0, -1, 0);
    spill(w, buildable, sq, 15, 1, 1, -1, 0);
    spill(w, buildable, sq, 9, 8, 1, 11, 1);
    spill(w, buildable, sq, 8, 7, 1, 11, 1);
    spill(w, buildable, sq, 7, 6, 1, 11, 1);
    spill(w, buildable, sq, 6, 11, 2, -1, 0);
    spill(w, buildable, sq, 13, 12, 2, -1, 0);
    spill(w, buildable, sq, 12, 10, 2, -1, 0);
    spill(w, buildable, sq, 11, 10, 2, -1, 0);
    spill(w, buildable, sq, 10, 2, 2, -1, 0);
    spill(w, buildable, sq, 4, 0, 1, -1, 0);
    spill(w, buildable, sq, 3, 1, 2, -1, 0);
    spill(w, buildable, sq, 2, 1, 3, -1, 0);
    spill(w, buildable, sq, 1, 0, 2, -1, 0);
    spill(w, buildable, sq, 0, -1, 0, -1, 0);
    return w;
}

/* 0x100921f5: the player's base squad (+0x121): `squad`, or with -1 the default (+0x123) */
int32_t __cdecl ai_set_base_squad(int32_t player, int32_t squad)
{
    uint8_t *a = AI + player * 0x143;
    P(int16_t, a, 0x121) = squad == -1 ? P(int16_t, a, 0x123) : (int16_t)squad;
    return P(int16_t, a, 0x121);
}

/* 0x10092060: the player's squad of `kind`: -0x1e its base squad, -0x14 the first squad,
 * otherwise the first with that kind (+0x18). -1 if none */
int32_t __cdecl ai_squad_of_kind(int32_t player, int32_t kind)
{
    if (kind == -0x1e)
        return P(int16_t, AI, player * 0x143 + 0x123);
    int32_t s = ai_list_first(player, 3);
    while (s != -1 && kind != -0x14 && P(int32_t, SQUADS, s * 0x130 + 0x18) != kind)
        s = squad_next(s);
    return s;
}

/* 0x10092102: a new squad of `kind` for the player (made the base squad with `base`), with
 * a second squad (+0xdc) of its own. The squad, or -1 */
int32_t __cdecl ai_squad_new(int32_t player, uint32_t kind, int base)
{
    int32_t s = squad_new(player, 3, 8, 0);
    uint8_t *ai = AI + player * 0x143;
    if (s != -1) {
        P(uint8_t, ai, 0x116)++;
        P(int16_t, ai, 0x121) = (int16_t)s;
        if (base)
            P(int16_t, ai, 0x123) = (int16_t)s;
        P(uint32_t, SQUADS, s * 0x130 + 0x18) = kind;
        P(int32_t, SQUADS, s * 0x130 + 0xdc) = squad_new(player, 2, 7, 0);
        P(int32_t, SQUADS, s * 0x130 + 300) = 1;
        ai_squads_changed(player, 0);
    }
    return s;
}

/* 0x10092ade: while the player has lost buildings (+0x6a), its task's squad's targets that
 * can be rebuilt by its race, are not being built and not flagged (+0xf1), get a rebuild
 * task */
void __cdecl ai_rebuild_lost(int32_t player, int32_t task)
{
    int32_t t = P(int32_t, SQUADS, P(int32_t, TASKS, task * 0x74 + 0x38) * 0x130 + 0x24);
    if (P(int32_t, AI, player * 0x143 + 0x6a) <= 0)
        return;
    for (; t != -1; t = target_next(player, t)) {
        int32_t id = P(int32_t, TARGETS, t * 0x120 + 0x20);
        if (!id)
            continue;
        uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
        if (can_rebuild(player, P(int32_t, TARGETS, t * 0x120 + 0x24), P(uint8_t, AI, player * 0x143 + 0xd)) &&
            !unit_repair_blocked((uint16_t)id) && u && !P(uint8_t, u, 0xf1))
            task_new_rebuild(player, t, task, 10);
    }
}

/* 0x10092c44: the base's building list (per race, 18 steps of {kind, count}, at the step
 * +0x102): if the player can afford it and has fewer of the step's kind than its count (and
 * the task is not the one already building, +0x13b), it reserves the costs (when it has
 * them) and asks for one; a power plant (0x17) when it has none sets +0x14b. The step moves
 * on either way */
void __cdecl ai_build_list_step(int32_t player, int32_t task)
{
    uint8_t *ai = AI + player * 0x143;
    int32_t race = P(int32_t, ai, 0xfe);
    int16_t step = (int16_t)P(int32_t, ai, 0x102);
    int32_t men = P(int32_t, ai, 0x10a), materials = P(int32_t, ai, 0x10e);
    if (race < 0 || !ai_can_afford(player))
        return;
    int16_t kind = (int16_t)P(int32_t, BUILD_LIST, race * 0x90 + step * 8);
    int16_t count = (int16_t)P(int32_t, BUILD_LIST, race * 0x90 + step * 8 + 4);
    if ((int32_t)P(uint16_t, ai, 0xac + kind * 2) < count && P(int32_t, ai, 0x13b) != task) {
        uint32_t k = P(uint8_t, ai, 0xd) + kind * 4;
        int32_t cm = kind_cost_men(k), cmat = kind_cost_materials(k);
        if (men <= cm && materials <= cmat)
            ai_reserve(player, cmat + 10, cm + 10);
        ai_request_unit(player, 4, kind, 5, task, 0, 4);
        if (kind == 0x17 && !P(uint16_t, ai, 0xac + kind * 2))
            P(int32_t, ai, 0x14b) = 1;
    }
    P(int32_t, ai, 0x102) = (int16_t)((step + 1) % 0x12);
}

/* 0x100933da: the squad review: only its timing remains */
int32_t __cdecl ai_squad_review(int32_t squad)
{
    ai_timing_start();
    return squad;
}

/* 0x10093150: sends the target's unit (+0x20) towards the squad's n-th target (counted round
 * its list, +0x24 / +0x34): to the meeting point of that target's unit; `target` is returned */
int32_t __cdecl ai_send_to_base(int32_t target, int32_t squad, uint32_t n, int32_t a4, int32_t a5)
{
    timeGetTime();
    uint8_t *sq = SQUADS + squad * 0x130;
    int32_t list = P(int32_t, sq, 0x20);
    int32_t x = 0, y = 0;
    uint32_t unit = P(uint32_t, TARGETS + target * 0x120, 0x20);
    int32_t t = P(int32_t, sq, 0x24);
    if (t == -1)
        return target;
    n %= P(uint16_t, sq, 0x34);
    while (n--)
        t = target_next(list, t);
    t = P(int32_t, TARGETS + t * 0x120, 0x20);
    int32_t spot = t ? pick_rendezvous(t, 0, 6) : -1;
    if (spot != -1 && unit) {
        IsoGetSectorCoordinates(g_iso, spot, &x, &y);
        uint32_t since = timeGetTime();
        unit_move_ai(unit, x, y, a4, a5);
        ai_timing_log(0x10, (const char *)ORIG_PTR(0x10152938), since);
    }
    return target;
}
