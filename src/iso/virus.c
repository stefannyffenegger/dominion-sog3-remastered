/* The game logic, 0x100bcd2f-0x100bd586: what an engineer does to a structure (cure,
 * repair, capture, infect) and a virus being implanted. Not reached by a test. */
#include "iso_core.h"
#include "events.h"
#include "playerset.h"
#include "power.h"
#include "threatmap.h"
#include "boarded.h"
#include "structdamage.h"
#include "netsellin.h"
#include "netsmall.h"
#include "unitowner.h"
#include "playerinfo.h"
#include "healthbar.h"
#include "walls.h"
#include "intfwave.h"
#include "buildinfo.h"
#include "aievent.h"
#include "vecscore.h"
#include "virus.h"

#define UNIT(id) I(uint8_t **, ISO_UNITS)[(id) & 0xffff]

/* 0x100bcfde: a virus put into structure `id` (+0x3e bit 12), by unit `by` (its virus bit
 * cleared; only walls and structures 0x40-0x87 take it) or, with `direct`, by player `by`.
 * The owner's "infected" mark for the kind (+0x2dcb) and by whom (+0x2de4) are set. By kind:
 * a wall post drops its links; a radar (0x54) turns the owner's fog to mode 2; a kind 0x80
 * recomputes the power grid and, like a kind 0x6c, sets timers (0x10056276, one every 4
 * ticks, 16 for 0x6c) to hit the owner's 0x90/0x9c buildings (0x6c) or its 0x84 structures
 * within 800 (0x80); a 0x84 sets one for itself. Except for 0x84 the owner hears 0x33 (if
 * local, with the build bar updated) and the AI event 0xb. An implanting unit of the same
 * event group (+0x2c) as the structure counts the event. */
void __cdecl virus_implant(uint32_t by, uint32_t id, int32_t direct)
{
    uint8_t *s = UNIT(id);
    uint8_t type = P(uint8_t, s, 0xc), owner = P(uint8_t, s, 0x14);
    if (!direct) {
        P(uint32_t, UNIT(by), 0x3e) &= ~0x1000u;
        if ((type < 0x40 || type > 0x4f) && (type < 0x50 || type > 0x87))
            return;
    }
    int32_t args[3] = {0, 0x20, 1};
    P(uint32_t, s, 0x3e) |= 0x1000;
    int32_t step = P(int32_t, s, 0x10) == 0x6c ? 0x10 : 4;
    int16_t kind = (int16_t)((P(int32_t, s, 0xc) - 0x40) / 4);
    I(uint8_t, owner * ISO_PLAYER_SIZE + kind + 0x2dcb) = 1;
    I(uint8_t, owner * ISO_PLAYER_SIZE + kind + 0x2de4) = direct ? (uint8_t)by : P(uint8_t, UNIT(by), 0x14);
    int32_t k = P(int32_t, s, 0x10);
    if (k == 0x40 || k == 0x44 || k == 0x48 || k == 0x4c) {
        post_drop(id);
    } else if (k == 0x54) {
        set_fog(owner, 2);
    } else if (k == 0x80 || k == 0x6c) {
        if (k == 0x80)
            power_grid_sum(owner);
        int32_t at = I(int32_t, 0x17dd) + 0x10;
        for (int32_t i = 0; i < I(int32_t, 0x1b43); i++) {
            uint32_t o = I(uint32_t *, 0xd67a)[i];
            uint8_t *u = UNIT(o);
            if (!u || P(uint8_t, u, 0x14) != owner)
                continue;
            int32_t d;
            if (k == 0x6c && (P(int32_t, u, 0x10) == 0x90 || P(int32_t, u, 0x10) == 0x9c))
                d = 0;
            else if (k == 0x80 && P(int32_t, u, 0x10) == 0x84)
                d = (int32_t)point_distance(P(int16_t, u, 0x52), P(int16_t, u, 0x54), P(int16_t, s, 0x52), P(int16_t, s, 0x54));
            else
                continue;
            if (d < 800) {
                args[0] = (int32_t)(o & 0xffff);
                timer_set((uint16_t)((int16_t)o + 100), at, 0, ORIG_PTR(0x10056276), args);
                at += step;
            }
        }
    } else if (k == 0x84) {
        args[0] = (int32_t)(id & 0xffff);
        timer_set((uint16_t)((int16_t)id + 100), I(int32_t, 0x17dd) + 0x10, 0, ORIG_PTR(0x10056276), args);
    }
    if (k != 0x84) {
        if (owner == I(uint32_t, 0x1b65)) {
            player_announce(owner, 0x33, 1);
            IsoUpdateIntfOptionsC(g_iso, owner);
        }
        ai_event(owner, 0xb, id & 0xffff, 0);
    }
    if (!direct && P(uint8_t, UNIT(by), 0x2c) && P(uint8_t, UNIT(by), 0x2c) == P(uint8_t, UNIT(id), 0x2c))
        event_count(P(uint8_t, UNIT(by), 0x2c));
}

/* the engineer's work on structure `s` for `player`: `by` an engineer unit (or 0 for a
 * player's own command: 0x100bcd2f) */
static int32_t engineer_work(uint8_t player, uint32_t by, uint32_t id)
{
    uint8_t *s = UNIT(id);
    P(uint8_t, s, 0x112) &= 0xfe;
    int host = !I(int32_t, 0x175) || I(int32_t, 0x148);
    uint8_t owner = P(uint8_t, s, 0x14);
    int friendly = by ? (P(uint8_t, UNIT(by), 0x14) == owner || (1u << (owner & 0x1f) & I(uint8_t, player * ISO_PLAYER_SIZE + 0x1ba0)))
                      : (owner == player || (1u << (owner & 0x1f) & I(uint8_t, player * ISO_PLAYER_SIZE + 0x1ba0)));
    if (friendly) {
        if (!(P(uint32_t, s, 0x3e) >> 12 & 1)) {
            if (host) {
                P(int16_t, s, 0xd6) = (int16_t)unit_max_health(s, 0);
                P(uint32_t, s, 0x3e) &= ~4u;
                unit_health_bar(id, 0);
                if (I(int32_t, 0x175))
                    net_send_unit_state((uint16_t)id);
                structure_damaged(id);
                P(uint8_t, s, 0x2d) = 4;
            }
        } else {
            virus_remove(id, 1);
        }
        return 1;
    }
    if (P(int16_t, s, 0x44) == -1)
        virus_remove(id, 0);
    else if (!(P(uint32_t, s, 0x3e) >> 12 & 1)) {
        if (by)
            virus_implant(by, id, 0);
        else
            virus_implant(player, id, 1);
        score_unit_gone(player, P(uint32_t, s, 0x10));
        return 1;
    }
    if (host) {
        if (I(int32_t, 0x175))
            net_send_change_player((uint16_t)id, player);
        unit_change_player(id, player, 1);
    }
    return 1;
}

/* 0x100bcd2f: an engineer of `player` uses structure `id` (+0x112 bit 0 cleared): its own
 * or an ally's is cured (with a virus) or, on the host or locally, repaired to full (+0x3e
 * bit 2 off, health bar, state sent, the damage look updated, +0x2d 4); an enemy's without
 * power (+0x44 -1) loses its virus and is captured; one with power and no virus is
 * infected (counted as lost); one with a virus is captured. 0 without a structure */
int32_t __cdecl engineer_use(uint8_t player, uint32_t id)
{
    if (!UNIT(id))
        return 0;
    return engineer_work(player, 0, id);
}

/* 0x100bca4c: the same done by engineer unit `by` at structure `id` (friendly: the same
 * player, or an ally of the engineer's player; the virus implanted through the unit). 0
 * without either. Not reached by a test (`action.c` and `step.c` called it
 * `unit_enter_building`). */
int32_t __cdecl unit_enter_building(uint32_t by, uint32_t id)
{
    if (!UNIT(by) || !UNIT(id))
        return 0;
    return engineer_work(P(uint8_t, UNIT(by), 0x14), by, id);
}

/* 0x100f39ac (exported): outside network games the first player with one unit selected
 * infects that structure (types 0x40-0x9f) at once (by player 0), or cures it when it has a
 * virus. Not reached by a test. */
void __cdecl IsoInstantVirusC(uint8_t *iso)
{
    g_iso = iso;
    if (I(int32_t, 0x175))
        return;
    int32_t p = -1;
    for (int32_t k = 0; k < 8; k++)
        if (I(int32_t, 0x1b23 + k * 4) == 1) {
            p = k;
            break;
        }
    if (p == -1)
        return;
    uint16_t id = I(uint16_t *, 0x193c + p * 4)[0];
    uint8_t *u = id ? UNIT(id) : NULL;
    if (!u || P(int32_t, u, 0x10) <= 0x3f || P(int32_t, u, 0x10) >= 0xa0)
        return;
    if (!(P(uint32_t, u, 0x3e) >> 12 & 1))
        virus_implant(0, id, 1);
    else
        virus_remove(id, 1);
}
