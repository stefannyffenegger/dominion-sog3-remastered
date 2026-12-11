/* The game logic, 0x10058bf5-0x1005972f: a unit changing its owner (captured, converted or
 * given by a scenario). Not reached by a test. */
#include "iso_core.h"
#include "skirmish.h"
#include "walls.h"
#include "aievent.h"
#include "boarded.h"
#include "buildinfo.h"
#include "combat.h"
#include "events.h"
#include "healthbar.h"
#include "intfwave.h"
#include "misc.h"
#include "netrequest.h"
#include "orders2.h"
#include "playerstate.h"
#include "popupitem.h"
#include "power.h"
#include "powericon.h"
#include "radarmap.h"
#include "screen.h"
#include "structcmd.h"
#include "unitcolor.h"
#include "unit.h"
#include "unitheal.h"
#include "unitstand.h"
#include "vecscore.h"
#include "view.h"
#include "weapons.h"
#include "wells.h"
#include "unitowner.h"

#define WELL(i) (g_iso + (i) * 0x2b + 0x1097)

/* 0x10058bf5: unit `id` goes over to `player` (not when it is already its, or +0xf3 is
 * set). With `tell` the local player hears 0x38 for a soldier, vehicle or aircraft
 * (types 0x18-0x3f) changing to or from it, or 0x4b for a structure becoming its. The
 * popup menu closes if the unit is selected; the unit leaves its sector, keeps its old
 * owner (+0x191), takes the new colour in a network game, and the score, main plant and
 * +0xd6f9 entries move (0x1007ea33, `player_replace_d6cb`, `player_replace_d6f9`); the AI
 * hears event 1. A structure stops its repair, loses its icons (except a type 0x50's
 * power icon), a pad's (types 0x60-0x63) aircraft on it dies, a plant's unit inside halts,
 * a virus in it is removed, and it leaves its power grid (a type 0x50 is sold afterwards).
 * Then the unit is the new player's: back into the sector, no attack, nobody targets it,
 * the unit counts move (a unit still being built, state '#', only in +0x1b8f), both
 * players' selections drop it (a selected one goes into the local player's selection
 * again with its health bar). A structure joins the new grid; a refinery gets the new
 * player's indicator and its well's owner (+0x27); a radar (0x54) of the local player's
 * turns the radar on; power icons are marked again. Events, build levels (in play) and the
 * AI (event 0, outside a network game) follow; the old player may have lost
 * (`player_check_lost`); a wall piece (0x40-0x4f) gets 0x1007a96b. */
void __cdecl unit_change_player(uint32_t id, int16_t player, int32_t tell)
{
    if (player < 0)
        return;
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    int sell = 0;
    if (!u)
        return; /* (the original goes on with a null unit for a player above 7) */
    uint32_t old = P(uint8_t, u, 0x14);
    if ((int32_t)player == (int32_t)old || P(uint8_t, u, 0xf3))
        return;
    int32_t type = P(int32_t, u, 0xc), me = I(int32_t, 0x1b65);
    if (tell) {
        uint32_t sound = 0;
        if (type >= 0x18 && type <= 0x3f && (I(uint32_t, 0x1b65) == old || me == player))
            sound = 0x38;
        else if (type > 0x3f && type < 0xa0 && me == player)
            sound = 0x4b;
        if (sound)
            player_announce((uint32_t)me, sound, 1);
    }
    if (I(int32_t, 0xdaf0) && P(uint8_t, u, 0x2e))
        IsoHidePopupMenuC(g_iso);
    if (P(int16_t, u, 0x1a1) != -1)
        unit_sector_update(id, 2, 0);
    P(int16_t, u, 0x191) = (int16_t)old;
    if (I(int32_t, 0x175))
        unit_color_change(g_iso, id & 0xffff, I(uint32_t, player * ISO_PLAYER_SIZE + 0x1ba2),
                          I(uint8_t, player * ISO_PLAYER_SIZE + 0x1b9f));
    score_transfer(player, old, P(uint32_t, u, 0x10));
    player_replace_d6cb(id & 0xffff, P(uint8_t, IPA(uint8_t *, ISO_UNITS, id & 0xffff), 0x14));
    player_replace_d6f9(id & 0xffff, P(uint8_t, IPA(uint8_t *, ISO_UNITS, id & 0xffff), 0x14));
    if ((!I(int32_t, 0x175) || skirmish_net_ai()))
        ai_event(P(uint8_t, IPA(uint8_t *, ISO_UNITS, id & 0xffff), 0x14), 1, id & 0xffff, 1);
    uint8_t np = (uint8_t)player;
    if (type > 0x3f && type < 0xa0) {
        struct_set_repair(id, 0, 0);
        if (P(int16_t, u, 0x4a) > -1 && P(int32_t, u, 0x10) != 0x50) {
            power_icon_hide(P(uint16_t, u, 0x4a));
            P(uint16_t, u, 0x4a) = 0xffff;
        }
        for (int off = 0x4c; off <= 0x50; off += 2)
            if (P(int16_t, u, off) > -1) {
                power_icon_hide(P(uint16_t, u, off));
                P(uint16_t, u, off) = 0xffff;
            }
        uint16_t pad = P(uint16_t, u, 0x108);
        uint8_t *a;
        if (P(int32_t, u, 0x10) > 0x5f && P(int32_t, u, 0x10) < 100 && pad && (a = IPA(uint8_t *, ISO_UNITS, pad))) {
            unit_kill(pad, 0x20, 1, 0);
            if (!(P(uint32_t, a, 0x3e) >> 30 & 1)) {
                score_unit_killed(P(uint32_t, a, 0x10), P(uint8_t, a, 0x14), np);
                P(uint32_t, a, 0x3e) |= 0x40000000;
            }
        }
        if (type >= 100 && type < 0x68 && P(int16_t, u, 0x9a)) {
            unit_halt(((uint32_t)(uintptr_t)u & 0xffff0000) | P(uint16_t, u, 0x9a));
            P(uint16_t, u, 0x9a) = 0;
        }
        if (P(uint32_t, u, 0x3e) >> 12 & 1)
            virus_remove(id, 0);
        if (P(int32_t, u, 0x10) == 0x50)
            sell = 1;
        power_structure_removed(id);
    }
    uint16_t sid = (uint16_t)id;
    unit_effects_clear(sid);
    P(uint8_t, u, 0x14) = np;
    unit_sector_update(id, 1, 0);
    unit_end_attack(id, 1);
    targets_forget(id & 0xffff, (uint32_t)(int32_t)player);
    if (P(uint8_t, u, 0x196) == '#') {
        I(int32_t, old * ISO_PLAYER_SIZE + 0x1b8f)--;
        I(int32_t, player * ISO_PLAYER_SIZE + 0x1b8f)++;
    } else {
        player_unit_lost(old, (uint8_t)type);
        I(int32_t, old * ISO_PLAYER_SIZE + 0x1b8b)--;
        player_unit_built((uint32_t)(int32_t)player, (uint8_t)type);
        I(int32_t, player * ISO_PLAYER_SIZE + 0x1b8b)++;
    }
    uint8_t selected = P(uint8_t, u, 0x2e);
    selection_remove(id & 0xffff, old, 1);
    selection_remove(id & 0xffff, (uint32_t)(int32_t)player, 1);
    if (selected) {
        IP(uint16_t *, 0x193c + me * 4)[I(int32_t, 0x1b23 + me * 4)] = sid;
        I(int32_t, 0x1b23 + me * 4)++;
        P(uint8_t, u, 0x2e) = 1;
        unit_health_bar(id, 0);
    }
    if (type > 0x3f && type < 0xa0) {
        power_structure_placed(sid);
        if (P(int32_t, u, 0x10) == 0x5c) {
            if (PP(void *, u, 0x102)) {
                SpriteHide(IP(void *, 0x181e), PP(void *, u, 0x102), 1);
                RtDelete(IP(void *, ISO_APP), P(uint32_t, u, 0xfe));
                P(uint32_t, u, 0xfe) = 0;
                PP_SET(void *, u, 0x102, 0);
            }
            uint8_t *w = P(int32_t, u, 0xfa) < 0 ? NULL : WELL(P(int32_t, u, 0xfa));
            if (w) {
                P(int32_t, w, 0x27) = player;
                radar_plot_object(w, 0, 1);
            }
            if (me == player) {
                refinery_indicator_add(sid);
                well_info_update(u, w);
            }
        }
        if (P(int32_t, u, 0x10) == 0x54 && P(uint8_t, u, 0x14) == I(uint32_t, 0x1b65) && !I(int32_t, 300))
            radar_show(1);
        power_mark_all(1);
    }
    if (P(uint8_t, u, 0x2c))
        event_count(P(uint8_t, u, 0x2c));
    if (I(int32_t, 0x17f5) == 4) {
        build_level_update(P(uint32_t, u, 0x10), np, P(uint8_t, u, 0x30), 1);
        build_level_update(P(uint32_t, u, 0x10), (uint8_t)old, P(uint8_t, u, 0x30), 2);
    }
    if ((!I(int32_t, 0x175) || skirmish_net_ai()))
        ai_event(P(uint8_t, u, 0x14), 0, id & 0xffff, 0);
    if (!I(int32_t, 0x168))
        player_check_lost((uint8_t)old);
    if (sell && (!I(int32_t, 0x175) || I(int32_t, 0x148)))
        IsoSendSellUnitRequest(g_iso, id & 0xffff);
    if (type > 0x3f && type < 0x50)
        wall_owner_changed(id);
}
