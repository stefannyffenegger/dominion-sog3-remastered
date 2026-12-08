/* The game logic, 0x10068e16 and 0x1006a268-0x1006ab64: what some weapon effects do when
 * they hit or end: placing a unit, the EMP that stops units for a while, converting a unit
 * to another player. An effect is a 0x44-byte entry of the effects list (+0xd6db): its
 * sprite at +0, the unit it carries or came from at +8, its target at +0xa. Not reached
 * by a test. */
#include <string.h>
#include "iso_core.h"
#include "unitlists.h"
#include "shade.h"
#include "spot.h"
#include "unitorder.h"
#include "vision.h"
#include "unit.h"
#include "weapons.h"
#include "sound.h"
#include "orders2.h"
#include "unitstand.h"
#include "unitheal.h"
#include "intfwave.h"
#include "netsmall.h"
#include "unitcolor.h"
#include "sector.h"
#include "devinfo.h"
#include "unitsettarget.h"
#include "unitowner.h"
#include "effecthit.h"

#define EFFECT(id) (IP(uint8_t *, 0xd6db) + ((id) & 0xffff) * 0x44)
#define UNIT(id) IPA(uint8_t *, ISO_UNITS, (id) & 0xffff)

/* the effect's sprite goes, the entry is cleared and leaves the list */
static void effect_clear(uint32_t id)
{
    uint8_t *e = EFFECT(id);
    void *s = PP(void *, e, 0);
    SpriteHide(IP(void *, 0x181e), s, 1);
    SpriteEmptyQueue(IP(void *, 0x181e), s);
    SpriteSetProcessMsgs(IP(void *, 0x181e), s, 0);
    memset(EFFECT(id), 0, 0x44);
    object_list_remove(id);
}

/* 0x10068e16: an effect carrying unit +8 ends: the unit is put down at the free spot
 * nearest its place in the direction of its target cell (+0x183, +0x185), gets order 0x43,
 * sees around it (radius 6) and goes back into its sector with its new tile (+0x56) */
void __cdecl effect_place_end(uint32_t id)
{
    uint32_t unit = P(uint16_t, EFFECT(id), 8);
    effect_clear(id);
    uint8_t *u = UNIT(unit);
    if (!u)
        return;
    int32_t x = P(int16_t, u, 0x52), y = P(int16_t, u, 0x54), cell;
    int32_t dir = direction_between(P(int16_t, u, 0x52), P(int16_t, u, 0x54), P(int16_t, u, 0x183), P(int16_t, u, 0x185));
    formation_spot(unit, 3, 1, (uint32_t)(int16_t)G(int32_t, 0x10157350 + dir * 4), &x, &y, &cell, 1, 0);
    P(int16_t, u, 0x52) = (int16_t)x;
    P(int16_t, u, 0x54) = (int16_t)y;
    unit_order(unit, 0x43, 1, 0);
    iso_reveal(P(int16_t, u, 0x52), (uint32_t)P(int16_t, u, 0x54), P(uint8_t, u, 0x14), 6, 0xffffffff,
               P(uint16_t, u, 0x1cb), 0);
    int tx = P(int16_t, u, 0x52), ty = P(int16_t, u, 0x54), a, b;
    P(int32_t, u, 0x56) = IsoVTilePos(g_iso, &tx, &ty, &a, &b);
    unit_sector_update(unit, 1, 0);
}

/* 0x1006a268: an EMP effect ends: every unit in its area is hit (`unit_emp_hit`), its
 * sound (0xd2) plays, and it goes */
void __cdecl effect_emp_end(uint32_t id)
{
    uint8_t *e = EFFECT(id);
    effect_area_hit(id, 0, unit_emp_hit);
    projectile_sound(e, 0xd2, 0, 0);
    effect_clear(id);
}

/* 0x1006a347: an effect ends with sound 0xd2: its target's +0x1cb unit goes to build-up
 * state 3, the unit it came from stops attacking */
void __cdecl effect_capture_end(uint32_t id)
{
    uint8_t *e = EFFECT(id);
    uint16_t target = P(uint16_t, e, 10);
    projectile_sound(e, 0xd2, 0, 0);
    void *s = PP(void *, e, 0);
    SpriteHide(IP(void *, 0x181e), s, 1);
    SpriteEmptyQueue(IP(void *, 0x181e), s);
    SpriteSetProcessMsgs(IP(void *, 0x181e), s, 0);
    uint8_t *t = UNIT(target);
    if (t)
        unit_buildup_set(((uint32_t)(uintptr_t)t & 0xffff0000) | P(uint16_t, t, 0x1cb), 3);
    if (UNIT(P(uint16_t, e, 8)))
        unit_end_attack(((uint32_t)(uintptr_t)e & 0xffff0000) | P(uint16_t, e, 8), 1);
    memset(EFFECT(id), 0, 0x44);
    object_list_remove(id);
}

/* 0x1006a48d: the EMP hits unit `id`: a soldier, vehicle or aircraft (types 0x18-0x3f) or a
 * wall piece (0x40-0x4f) turns colour map 5 and stops (+0x2d 2, +0x10e bit 12) for 300
 * ticks (+0x1c9); locally it halts and the local player hears 0x4d. The host of a network
 * game tells the others (0xc42) */
void __cdecl unit_emp_hit(uint32_t id)
{
    uint8_t *u = UNIT(id);
    int32_t type = u ? P(int32_t, u, 0xc) : 0;
    if ((id & 0xffff) && u && ((type > 0x17 && type < 0x40) || (type > 0x3f && type < 0x50))) {
        IsoSetSpriteColorMapC(g_iso, P(uint32_t, u, 0), 5);
        P(uint8_t, u, 0x2d) = 2;
        P(uint16_t, u, 0x1c9) = 300;
        P(uint32_t, u, 0x10e) |= 0x1000;
        if (!I(int32_t, 0x175) || unit_is_local_u(u)) {
            unit_halt(id);
            player_announce(I(uint32_t, 0x1b65), 0x4d, 1);
        }
    }
    if (I(int32_t, 0x175) && I(int32_t, 0x148))
        net_send_c42((uint16_t)id, 1);
}

/* 0x1006a5c1: the EMP wears off unit `id` (+0x10e bit 12): its colours come back (its
 * player's colour in a network game) */
void __cdecl unit_emp_recover(uint32_t id)
{
    uint8_t *u = UNIT(id);
    if (!u || !(P(uint32_t, u, 0x10e) >> 12 & 1) || !P(uint32_t, u, 0))
        return;
    P(uint32_t, u, 0x10e) &= ~0x1000u;
    P(uint16_t, u, 0x1c9) = 0xffff;
    if (!I(int32_t, 0x175)) {
        IsoSetSpriteColorMapC(g_iso, P(uint32_t, UNIT(id), 0), 0);
    } else {
        uint32_t p = P(uint8_t, UNIT(id), 0x14);
        unit_color_change(g_iso, id & 0xffff, I(uint32_t, p * ISO_PLAYER_SIZE + 0x1ba2), I(uint8_t, p * ISO_PLAYER_SIZE + 0x1b9f));
    }
    P(uint8_t, UNIT(id), 0x2d) = 2;
}

/* 0x1006a71e: a conversion effect's tick: it counts up (+0x3a) to its length (+0x3c); a
 * third of the way, with both units there, the target goes over to the shooter's player
 * (`unit_convert`; in a network game only the host does it and tells the others, 0xc43).
 * At the end its kind's end handler (0x10157158) runs: 0. Otherwise 1 */
int32_t __cdecl effect_convert_tick(uint32_t id)
{
    uint8_t *e = EFFECT(id);
    uint16_t target = P(uint16_t, e, 10), from = P(uint16_t, e, 8);
    P(int16_t, e, 0x3a)++;
    if (P(int16_t, e, 0x3a) >= P(int16_t, e, 0x3c)) {
        typedef void(__cdecl * End)(uint32_t);
        End end = GP(End, 0x10157158 + P(int32_t, PP(uint8_t *, e, 0x16), 0x50) * 0x18);
        if (end)
            end(id);
        return 0;
    }
    if (!target || !UNIT(target))
        return 1;
    if (I(int32_t, 0x175) && !I(int32_t, 0x148))
        return 1;
    if (P(int16_t, e, 0x3c) / 3 == P(int16_t, e, 0x3a) && UNIT(from) && UNIT(target)) {
        unit_convert(from, target, P(uint8_t, UNIT(from), 0x14), P(int16_t, e, 0x12));
        if (I(int32_t, 0x175))
            net_send_c43(from, target, P(uint8_t, UNIT(from), 0x14), P(uint16_t, e, 0x12));
    }
    return 1;
}

/* 0x1006a8f9: unit `id` is converted to `player` by `by`: its effects end, it smokes
 * (+0x1bd: 0x44 for a small unit, below 0xc80 in +0xb8 times +0xba, else 0x43; +0x1b3
 * 0x2d), the weapon's sound plays (0xd2), it changes owner (telling the player), and `by`
 * stops targeting (+0x18b) and takes action 0x1e */
void __cdecl unit_convert(uint32_t by, uint32_t id, int16_t player, int16_t weapon)
{
    uint8_t *u = UNIT(id);
    if (!(id & 0xffff) || !u)
        return;
    unit_effects_clear((uint16_t)id);
    u = UNIT(id);
    P(uint16_t, u, 0x1bd) = (int32_t)((uint32_t)P(uint16_t, u, 0xb8) * P(uint16_t, u, 0xba)) < 0xc80 ? 0x44 : 0x43;
    unit_damage_effects(id);
    P(uint16_t, UNIT(id), 0x1b3) = 0x2d;
    weapon_sound((uint32_t)(int32_t)weapon, 0xd2, P(int16_t, UNIT(id), 0x52), P(int16_t, UNIT(id), 0x54), 0, 0);
    unit_change_player(id, player, 1);
    uint8_t *b = UNIT(by);
    unit_set_target((uint16_t)by, 0);
    P(uint16_t, b, 0x18b) = 0;
    unit_set_action(by, 0x1e, 1, 0);
}

/* 0x1006aaad: an effect ends with nothing more */
void __cdecl effect_end_plain(uint32_t id) { effect_clear(id); }
