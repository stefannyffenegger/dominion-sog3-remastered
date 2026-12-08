/* The game logic, 0x100a0285-0x100a0530: small lookups of a player's counts, the clock and
 * the difficulty, whether a structure may be rebuilt; 0x100a10e5-0x100a15a9: sending a unit
 * to a meeting point; 0x100a214a-0x100a25ce: healing, a unit flag, IsoBlastText, a unit's
 * maximum health and shares of it; 0x100a37fa: the tech tree's test. */
#include "iso_core.h"
#include "mainplant.h"
#include "buildtick.h"
#include "aircraft.h"
#include "healthbar.h"
#include "recon.h"
#include "rendezvous.h"
#include "sound.h"
#include "spot.h"
#include "unitmove.h"
#include "unitorder.h"
#include "debugtime.h"
#include "unitsettarget.h"
#include "netstatein.h"
#include "playerinfo.h"
#include "crt.h"
#include "imports.h"

#define UNIT(k) (IPA(uint8_t *, ISO_UNITS, (k) & 0xffff))

/* 0x100a0285: the player's +0x1b9b count */
int32_t __cdecl player_count_1b9b(int32_t p) { return I(int32_t, p * ISO_PLAYER_SIZE + 0x1b9b); }

/* 0x100a02b6: the player's +0x1b97 count */
int32_t __cdecl player_count_1b97(int32_t p) { return I(int32_t, p * ISO_PLAYER_SIZE + 0x1b97); }

/* 0x100a0339: whether the player may rebuild kind*4+side: a structure kind (0x40-0x83)
 * with a repair entry (iso+0x1980, not -1) that the player can repair (0x100a60bb) */
int32_t __cdecl can_rebuild(int32_t player, int32_t kind, uint32_t side)
{
    uint32_t k = (uint32_t)(kind * 4) + side;
    if (k < 0x40 || k >= 0x84)
        return 0;
    uint8_t *t = IP(uint8_t *, 0x1980);
    if (PP(int32_t *, t, 0)[P(int32_t, t, 0x2c) * (int32_t)(k - 0x40)] == -1)
        return 0;
    if (!can_repair((uint8_t)(kind * 4), (uint8_t)player))
        return 0;
    return 1;
}

/* 0x100a03cf: sets the unit's +0xd6cb mark for player p (0x100e90da), if there is a unit */
void __cdecl ai_unit_mark(uint32_t p, uint32_t unit)
{
    if (unit & 0xffff)
        main_plant_set(unit, 0, p);
}

/* 0x100a04d3: the percentage of the map the player has not seen */
uint32_t __cdecl player_unseen(int32_t p) { return (uint16_t)percent_unseen((int16_t)p); }

/* 0x100a04f4: the difficulty (0-2, iso+0x106a) */
uint32_t __cdecl game_difficulty(void) { return I(uint8_t, 0x106a); }

/* 0x100a0513: the game clock (iso+0x17dd) */
uint32_t __cdecl game_clock_17dd(void) { return I(uint32_t, 0x17dd); }

/* 0x100a10e5: sends the unit to a meeting point (0x1004b905) through 0x100a1196, unless it
 * is in state 0xd; the result, or -1 */
int32_t __cdecl unit_send_to_meeting(uint32_t id, int32_t a2, int32_t a3, int32_t a4)
{
    int32_t r = -1;
    if (!(id & 0xffff) || !UNIT(id) || P(uint8_t, UNIT(id), 0x196) == 0xd)
        return r;
    r = pick_rendezvous((int32_t)(id & 0xffff), 0, 6);
    if (r > -1)
        r = unit_send_to_kt(id, r, a2, a3, a4);
    return r;
}

/* 0x100a13e9: moves the unit to a meeting point (`spot`, or one picked), keeping it in
 * +0x74; once the move is given it leaves its partner (+0x9a both ways) and gets state and
 * action 0x1e. The meeting point, or -1 */
int32_t __cdecl unit_go_to_meeting(uint32_t id, int32_t kt_first, int32_t spot)
{
    int32_t r = -1;
    if (!(id & 0xffff) || !UNIT(id))
        return r;
    r = spot > -1 ? spot : pick_rendezvous((int32_t)(id & 0xffff), kt_first, 6);
    if (r <= -1)
        return r;
    int x, y, cell;
    IsoGetSectorCoordinates(g_iso, r, &x, &y);
    P(int16_t, UNIT(id), 0x74) = (int16_t)x;
    P(int16_t, UNIT(id), 0x76) = (int16_t)y;
    formation_spot(id, 3, 3, 0, &x, &y, &cell, 0, 0);
    if (unit_move_order(id, (int16_t)x, (int16_t)y, 2, 0, 0, 1, 0, 0, 0)) {
        uint16_t partner = P(uint16_t, UNIT(id), 0x9a);
        if (partner) {
            P(uint16_t, IPA(uint8_t *, ISO_UNITS, partner), 0x9a) = 0;
            P(uint16_t, UNIT(id), 0x9a) = 0;
        }
        unit_set_state(id, 0x1e);
        unit_set_action(id, 0x1e, 1, 0);
    }
    return r;
}

/* 0x100a214a: heals the unit by its type's +0x14 (if positive), up to its maximum, updates
 * its health bar and turns selection state 1 into 2 */
void __cdecl unit_heal(uint8_t *u)
{
    if (!u)
        return;
    int16_t h = (int16_t)P(int32_t, PP(uint8_t *, u, 0x32), 0x14);
    if (h > 0)
        P(int16_t, u, 0xd6) = (int16_t)(P(int16_t, u, 0xd6) + h);
    int32_t max = (int16_t)unit_max_health(u, 0);
    if (P(int16_t, u, 0xd6) > max)
        P(int16_t, u, 0xd6) = (int16_t)max;
    unit_health_bar(P(uint16_t, u, 0x1cb), 0);
    if (P(uint8_t, u, 0x2d) == 1)
        P(uint8_t, u, 0x2d) = 2;
}

typedef void(__cdecl *leave_fn)(uint8_t *u);

/* 0x100a2200: sets a unit's +0x2a flag; clearing it calls its type's leave handler
 * (0x10118d90), except for kinds 0x40-0x9f */
void __cdecl unit_set_flag_2a(uint8_t *u, uint8_t v)
{
    if (!u)
        return;
    if ((P(int32_t, u, 0x10) < 0x40 || P(int32_t, u, 0x10) > 0x9f) && P(uint8_t, u, 0x2a) && !v) {
        int32_t k = P(int32_t, PP(uint8_t *, u, 0x32), 4);
        if (k >= 0 && GP(leave_fn, 0x10118d90 + k * 12))
            GP(leave_fn, 0x10118d90 + k * 12)(u);
    }
    P(uint8_t, u, 0x2a) = v;
}

#define g_rand crt_rand
#define BF_BlastText ((int(__cdecl *)(void *, void *, uint32_t, void *, int, int, const char *, int))imp_BF_BlastText)

/* IsoBlastText: draws string `text` with the font resource `font` into `dib`, in colour set
 * 1 or 2 (0x101460f8, 0x101450f8; anything else none) */
int32_t __cdecl IsoBlastTextC(uint8_t *iso, uint32_t font, uint32_t dib, int32_t colours, uint32_t text, int x, int y)
{
    g_iso_SET(iso);
    const char *s = RtGetString(IP(void *, ISO_APP), text);
    if (!s)
        return 0;
    void *res = RtGetResource(IP(void *, ISO_APP), font);
    if (!PTR32_AT(void *, res, 0))
        return 0;
    void *c = colours == 1 ? ORIG_PTR(0x101460f8) : colours == 2 ? ORIG_PTR(0x101450f8) : 0;
    return BF_BlastText(IP(void *, 0x1812), PTR32_AT(void *, res, 0), dib, c, x, y, s, 0);
}

/* 0x100a23e0: the unit's maximum health at an upgrade level (its own, +0x30, for 0): the
 * type's base (+0x10), plus +0x14 from level 2. Only the low 16 bits count at level 0-1 */
uint32_t __cdecl unit_max_health(uint8_t *u, uint8_t level)
{
    uint8_t l = level ? level : P(uint8_t, u, 0x30);
    uint8_t *t = PP(uint8_t *, u, 0x32);
    if (l < 2)
        return ((uint32_t)(uintptr_t)t & 0xffff0000) | P(uint16_t, t, 0x10);
    return (uint32_t)(P(int16_t, t, 0x10) + P(int32_t, t, 0x14));
}

/* 0x100a24d0: the type's percentage (+0x94) of the unit's maximum health */
int32_t __cdecl unit_health_share(uint8_t *u, uint8_t level)
{
    if (!u)
        return 0;
    uint8_t l = level ? level : P(uint8_t, u, 0x30);
    int32_t h = (int16_t)unit_max_health(u, l);
    long double v = (long double)P(int32_t, PP(uint8_t *, u, 0x32), 0x94) / (long double)G(float, 0x101131f8);
    return (int32_t)(int64_t)((long double)h * v);
}

/* 0x100a2550: the type's percentage (+0x98) of the unit's maximum health at a level (its
 * own for 0); for no unit 0 in the low 16 bits */
int32_t __cdecl unit_health_share_98(uint8_t *u, uint8_t level)
{
    if (!u)
        return 0;
    uint8_t l = level ? level : P(uint8_t, u, 0x30);
    int32_t h = (int16_t)unit_max_health(u, l);
    long double v = (long double)P(int32_t, PP(uint8_t *, u, 0x32), 0x98) / (long double)G(float, 0x101131f8);
    return (int32_t)(int64_t)((long double)h * v);
}

/* 0x100a37fa: the tech tree's test whether the player may build kind (kind*4+side):
 * without `check` not while the kind's build slot (+0xcc) is taken (iso+0x2ce); then the
 * kind must be allowed at the player's tech tier (iso+0x1968) and each of its up to 10
 * prerequisites (iso+0x18e4: a kind, +1000 for level 2) must stand at that level (the
 * player's counts at +0x182) - except that kind 0x50 passes on a missing one when the
 * player has none of it; aircraft also need a landing pad */
int32_t __cdecl tech_allows(uint8_t player, int32_t kind, int32_t check)
{
    if (!check) {
        uint8_t *rt = IP(uint8_t *, 0x197c);
        int32_t v = PP(int32_t *, rt, 0)[P(int32_t, rt, 0x2c) * kind + 0x33];
        if (I(int32_t, 0x2ce + v * 49 + player * 196))
            return 0;
    }
    int32_t base = kind & ~3, k4 = base >> 2;
    uint8_t tier = I(uint8_t, player * ISO_PLAYER_SIZE + 0x1baa);
    uint8_t *tt = IP(uint8_t *, 0x1968);
    if (!PP(int32_t *, tt, 0)[P(int32_t, tt, 0x2c) * k4 + tier]) {
        iso_debug_print();
        return 0;
    }
    uint8_t *pre = IP(uint8_t *, 0x18e4);
    for (int32_t i = 0; i < 10; i++) {
        int32_t r = PP(int32_t *, pre, 0)[P(int32_t, pre, 0x2c) * k4 + i];
        if (r == -1)
            break;
        uint8_t need = 1;
        if (r >= 1000)
            r -= 1000, need = 2;
        r >>= 2;
        if (I(uint8_t, player * 41 + r + 0x182) < need)
            return base == 0x50 && !I(uint8_t, player * 41 + k4 + 0x182);
    }
    if (base >= 0x30 && base <= 0x37) {
        int32_t x, y;
        if (!pad_find(player, &x, &y, 0))
            return 0;
    }
    DebugStr((const char *)ORIG_PTR(0x10153c68));
    return 1;
}

/* 0x100a1196: unit `id` (a type that may move, +0x78; not in state 0xd) is sent to sector
 * `sector` offset by (dx, dy): its +0x74/+0x76 the point, a free spot there (way `k`), a
 * move order (spread rand % 5); a unit with a target or attacker drops them (and a plant's
 * unit inside, +0x9a, its link; a release is sent in a network game); state and action 0xd.
 * The sector, or -1. Not reached by a test. */
int32_t __cdecl unit_send_to_kt(uint32_t id, int32_t sector, int32_t dx, int32_t dy, int32_t k)
{
    uint8_t *u = UNIT(id);
    if (sector < 0 || !(id & 0xffff) || !u || !P(int32_t, PP(uint8_t *, u, 0x32), 0x78) || P(uint8_t, u, 0x196) == 0xd)
        return -1;
    int32_t r = g_rand();
    int32_t x, cell;
    int32_t y;
    IsoGetSectorCoordinates(g_iso, sector, &x, &y);
    x += dx;
    y += dy;
    P(int16_t, u, 0x74) = (int16_t)x;
    P(int16_t, u, 0x76) = (int16_t)y;
    formation_spot(id, 3, k, 0, &x, &y, &cell, 0, 0);
    unit_move_order(id, (int16_t)x, (int16_t)y, 2, (uint32_t)(int16_t)(r % 5), 0, (uint32_t)k, 0, 0, 1);
    if (P(int16_t, u, 0x17d) || P(int16_t, u, 0x18b)) {
        uint8_t *t = P(int16_t, u, 0x17d) ? IPA(uint8_t *, ISO_UNITS, P(uint16_t, u, 0x17d)) : NULL;
        if (t && P(uint16_t, t, 0x9a) == (id & 0xffff))
            P(uint16_t, t, 0x9a) = 0;
        P(uint16_t, u, 0x9a) = 0;
        unit_set_target((uint16_t)id, 0);
        P(int16_t, u, 0x18b) = 0;
        if (I(int32_t, 0x175))
            net_send_release((uint16_t)id);
    }
    unit_set_state(id, 0xd);
    unit_set_action(id, 0xd, 1, 0);
    return sector;
}
