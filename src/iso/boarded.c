/* The game logic, 0x100bd586-0x100bdbeb: a structure losing its virus, a unit getting into
 * a carrier, and getting out of one. */
#include "iso_core.h"
#include "unitheal.h"
#include "power.h"
#include "intfwave.h"
#include "buildinfo.h"
#include "aievent.h"
#include "debugtime.h"
#include "unitorder.h"
#include "unit.h"
#include "view.h"
#include "pathclear.h"
#include "pathrelease.h"
#include "waypath.h"
#include "healthbar.h"
#include "unitsettarget.h"
#include "boarded.h"

typedef void(__cdecl *hide_fn)(uint32_t, int32_t);

static uint8_t *U(uint32_t id) { return IPA(uint8_t *, ISO_UNITS, id & 0xffff); }

/* 0x100bd586, "ISO_RemoveVirus": structure `id` (kinds 0x40-0x87) is no longer infected
 * (+0x3e bit 12): kinds 0x40-0x4c halt (unit_halt), a power plant (0x80) recounts its grid,
 * the AI hears of it (event 0xc, not for 0x84), and with `announce` the player hears wave
 * 0x34. When no other unit of the player's of that kind is infected, the player's flag for
 * the kind (+0x2dcb + (kind - 0x40) / 4) is cleared; the local player's build options are
 * redone, and the virus sprite (+0x4c) is taken away. (The switch on the type sets its
 * "done" flag in every case, so the rest always runs.) */
void __cdecl virus_remove(uint32_t id, int32_t announce)
{
    uint8_t *u = U(id);
    uint8_t player = P(uint8_t, u, 0x14), kind = P(uint8_t, u, 0xc);
    iso_debug_print();
    if (!((kind >= 0x40 && kind <= 0x4f) || (kind >= 0x50 && kind <= 0x87)))
        return;
    P(uint32_t, u, 0x3e) &= 0xffffefff;
    switch (P(int32_t, u, 0x10)) {
    case 0x40:
    case 0x44:
    case 0x48:
    case 0x4c:
        unit_halt(id);
        break;
    case 0x80:
        power_grid_sum(P(uint8_t, u, 0x14));
        break;
    }
    if (P(int32_t, u, 0x10) != 0x84)
        ai_event(player, 0xc, id & 0xffff, 0);
    if (announce)
        player_announce(player, 0x34, 1);
    int32_t none = 1;
    for (int32_t k = 0; k < I(int32_t, 0x1b43) && none; k++) {
        uint16_t o = (uint16_t)IP(uint32_t *, 0xd67a)[k];
        uint8_t *w = U(o);
        if (o && w && (P(uint32_t, w, 0x3e) >> 12 & 1) && P(int32_t, w, 0xc) == P(int32_t, u, 0xc) &&
            P(uint8_t, w, 0x14) == P(uint8_t, u, 0x14))
            none = 0;
    }
    if (none)
        I(uint8_t, player * ISO_PLAYER_SIZE + (int16_t)((P(int32_t, u, 0xc) - 0x40) / 4) + 0x2dcb) = 0;
    if (player == I(uint32_t, 0x1b65))
        IsoUpdateIntfOptionsC(g_iso, player);
    if (P(int16_t, u, 0x4c) > -1) {
        iso_debug_print();
        power_icon_hide(P(uint16_t, u, 0x4c));
        P(int16_t, u, 0x4c) = -1;
    }
}

/* 0x100bd8e8: unit `id` is inside `carrier`: it stops where it is, facing 0, takes order
 * and state 0x50 / action 0x1e, is marked as carried (+0x10e bit 15), leaves the selection
 * and the map (hidden, out of its sector, its paths dropped; its type's handler at
 * 0x101545ec is told, with 2), and the carrier's health bar shows the load */
void __cdecl unit_boarded(uint32_t id, uint32_t carrier)
{
    uint8_t *u = U(id), *c = U(carrier);
    P(int16_t, u, 0x70) = P(int16_t, u, 0x52);
    P(int16_t, u, 0x72) = P(int16_t, u, 0x54);
    P(uint16_t, u, 0x18b) = 0;
    P(uint8_t, u, 0x79) = 0;
    P(uint8_t, u, 0x7b) = 0;
    P(uint8_t, u, 0x7a) = 0;
    P(uint8_t, u, 0x7d) = 1;
    unit_set_order_lock(id, 0x50);
    unit_order(id, 0x50, 1, 0);
    unit_set_state(id, 0x1e);
    unit_set_action(id, 0x1e, 1, 0);
    P(uint8_t, u, 0x158) = 0;
    P(uint32_t, u, 0x10e) |= 0x8000;
    selection_remove(id & 0xffff, P(uint8_t, u, 0x14), 0);
    SpriteHide(IP(void *, 0x181e), PP(void *, u, 4), 1);
    hide_fn hide = GP(hide_fn, 0x101545ec + P(int32_t, u, 0xc) * 0x44);
    if (hide)
        hide(id, 2);
    unit_sector_update(id, 2, 0);
    unit_path_clear(id);
    unit_saved_path_clear(id);
    path_release(id, -1, 1, 0);
    saved_path_drop(id, 1);
    unit_health_bar(carrier, 0);
    if (P(uint8_t, c, 0x2d) == 1)
        P(uint8_t, c, 0x2d) = 2;
}

/* 0x100bdab0: unit `id` is out of its carrier (+0x17d): the carrier's load (+0xf3) drops
 * by the unit's size (type +0xe4), and its health bar shows it. Unless the unit is under
 * action 0xc, its target and attack state are cleared; then it takes action 0x1e */
void __cdecl unit_got_out(uint32_t id)
{
    uint8_t *u = U(id), *c = U(P(uint16_t, u, 0x17d));
    if ((int32_t)P(uint8_t, c, 0xf3) > P(int32_t, PP(uint8_t *, u, 0x32), 0xe4))
        P(uint8_t, c, 0xf3) = (uint8_t)(P(uint8_t, c, 0xf3) - P(int32_t, PP(uint8_t *, u, 0x32), 0xe4));
    else
        P(uint8_t, c, 0xf3) = 0;
    unit_health_bar(P(uint16_t, u, 0x17d), 0);
    if (P(uint8_t, c, 0x2d) > 1)
        P(uint8_t, c, 0x2d) = 2;
    P(uint16_t, u, 0xf4) = 0;
    if (P(uint8_t, u, 0x196) != 0xc && P(uint8_t, u, 0x197) != 0xc) {
        unit_set_target(id, 0);
        P(uint16_t, u, 0x18b) = 0;
        P(uint16_t, u, 0x183) = 0;
        P(uint16_t, u, 0x185) = 0;
    }
    unit_set_action(id, 0x1e, 1, 0);
}
