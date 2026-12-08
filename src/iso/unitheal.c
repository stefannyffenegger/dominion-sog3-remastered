/* The game logic, 0x100dbdae-0x100dc1e7: a soldier in its resting pose getting health back,
 * and a unit halting. */
#include "iso_core.h"
#include "nethandlers.h"
#include "playerinfo.h"
#include "sector.h"
#include "debugtime.h"
#include "unitstand.h"
#include "unitorder.h"
#include "patrol.h"
#include "unitheal.h"
#include "flight.h"
#include "netsellin.h"
#include "healthbar.h"

#define health_bar ((void(__cdecl *)(uint32_t, int32_t))(void *)&unit_health_bar)
#define HW(u, off) (((uint32_t)(uintptr_t)(u) & 0xffff0000) | P(uint16_t, u, off))

/* 0x100dbdae: a unit of types 0-7 whose pose (+0x147) is the one for its direction
 * (0x2a + 3 * +0x79) and that is not at full health gains 1 point every 8th tick */
void __cdecl unit_rest_heal(uint8_t *u)
{
    if (P(int32_t, u, 0xc) < 0 || P(int32_t, u, 0xc) > 7)
        return;
    if (P(uint8_t, u, 0x79) * 3 + 0x2a != P(uint8_t, u, 0x147))
        return;
    if ((int16_t)unit_max_health(u, 0) <= P(int16_t, u, 0xd6) || (I(uint8_t, 0x17dd) & 7))
        return;
    P(int16_t, u, 0xd6)++;
    health_bar(HW(u, 0x395), 0);
    if (I(int32_t, 0x175) && unit_is_local_u(u))
        net_send_unit_state(HW(u, 0x395));
}

#define aircraft_halt ((void(__cdecl *)(uint32_t))(void *)&flight_release)

/* 0x100dbe86: unit `id` halts (in a network game only its owner does this). A hovercraft
 * (kinds 0x30-0x37) stops through 0x1008a1e1 and, in a network game, tells the others.
 * Another unit not boarding or getting in or out (+0x10e bits 4-6) nor under action 0x39
 * first halts the units it carries (a carrier type, +0xe0, with its cargo chain at +0xfa)
 * that are not doing so either, and is no longer taken (+0x112 bit 0); then it ends its
 * attack, stops going for its target (+0x1ab, +0x193 bits 2, 3, 6, 7), takes action 0x1e,
 * and a mobile unit (kind below 0x40) starts its patrol afresh and makes for its current
 * vector (+0x74/+0x76, or its place without one) */
void __cdecl unit_halt(uint32_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (!u || (I(int32_t, 0x175) && !unit_is_local_u(u)))
        return;
    if (P(int32_t, u, 0xc) >= 0x30 && P(int32_t, u, 0xc) <= 0x37) {
        aircraft_halt(id);
        if (I(int32_t, 0x175))
            net_send_halt((int16_t)id);
        return;
    }
    if ((P(uint32_t, u, 0x10e) >> 4 & 1) || (P(uint32_t, u, 0x10e) >> 6 & 1) || (P(uint32_t, u, 0x10e) >> 5 & 1))
        return;
    if (P(uint8_t, u, 0x196) == 0x39)
        return;
    if (P(int32_t, PP(uint8_t *, u, 0x32), 0xe0) && P(uint16_t, u, 0xfa)) {
        uint16_t c = P(uint16_t, u, 0xfa);
        while (c) {
            uint8_t *w = IPA(uint8_t *, ISO_UNITS, c);
            if (!w) {
                c = 0;
                continue;
            }
            uint16_t next = P(uint16_t, w, 0xfa);
            if (!(P(uint32_t, w, 0x10e) >> 4 & 1) && !(P(uint32_t, w, 0x10e) >> 6 & 1) && !(P(uint32_t, w, 0x10e) >> 5 & 1))
                unit_halt(c);
            c = next;
        }
        P(uint8_t, u, 0x112) &= 0xfe;
        iso_debug_print();
    }
    unit_end_attack(id, 1);
    P(uint16_t, u, 0x1ab) = 0;
    P(uint16_t, u, 0x193) &= 0xfffb;
    P(uint16_t, u, 0x193) &= 0xfff7;
    P(uint16_t, u, 0x193) &= 0xffbf;
    P(uint16_t, u, 0x193) &= 0xff7f;
    unit_set_action(id, 0x1e, 1, 0);
    if (P(int32_t, u, 0xc) < 0x40) {
        patrol_order(id, 0xffffffff, 1, 1, 0, 0, 0, 1);
        if (P(int16_t, u, 0x11b) < 1) {
            P(int16_t, u, 0x74) = P(int16_t, u, 0x52);
            P(int16_t, u, 0x76) = P(int16_t, u, 0x54);
        } else {
            P(int16_t, u, 0x74) = P(int16_t, IP(uint8_t *, 0x1984) + P(int16_t, u, 0x11b) * 0x12, 4);
            P(int16_t, u, 0x76) = P(int16_t, IP(uint8_t *, 0x1984) + P(int16_t, u, 0x11b) * 0x12, 6);
        }
    }
}
