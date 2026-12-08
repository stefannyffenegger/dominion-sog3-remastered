/* The game logic, 0x100db98e-0x100dbdae: a unit ending its attack, and stopping going for
 * its target. */
#include "iso_core.h"
#include "netsmall.h"
#include "groups.h"
#include "sector.h"
#include "unitorder.h"
#include "unitstand.h"
#include "waypoints.h"
#include "pathrelease.h"
#include "flight.h"
#include "ringstart.h"
#include "unitsettarget.h"

#define UNIT(k) (IPA(uint8_t *, ISO_UNITS, k))
#define NET I(int32_t, 0x175)
#define S193(u) P(uint16_t, u, 0x193)
#define fn_1008a1e1 ((void(__cdecl *)(uint32_t))(void *)&flight_release)
#define fn_100c6bd6 ((int32_t(__cdecl *)(uint32_t, int32_t))(void *)&unit_stance_set)
#define fn_100dcabd ((void(__cdecl *)(uint32_t, uint32_t))(void *)&unit_set_target)

/* 0x100db98e: unit `id` stops attacking. Hovercraft use 0x1008a1e1. A structure of types
 * 0x50-0x87 that this unit was the attacker of forgets it (+0x18b); with `clear` the target
 * goes too. The aim, burst and flags are reset, the path resumes, and the unit goes idle, or
 * back to following (+0x193 bit 2) */
void __cdecl unit_end_attack(uint32_t id, int32_t clear)
{
    uint8_t *u = UNIT(id & 0xffff);
    if (!u)
        return;
    if (P(int32_t, u, 0xc) >= 0x30 && P(int32_t, u, 0xc) <= 0x37) {
        fn_1008a1e1(id);
        return;
    }
    uint8_t *t = UNIT(P(uint16_t, u, 0x17d));
    if (t && P(uint16_t, t, 0x18b) == (id & 0xffff) && P(int32_t, t, 0xc) >= 0x50 && P(int32_t, t, 0xc) <= 0x87)
        P(uint16_t, t, 0x18b) = 0;
    if (clear)
        fn_100dcabd(id, 0);
    P(uint16_t, u, 0x183) = 0;
    P(uint16_t, u, 0x185) = 0;
    S193(u) &= 0xfffe;
    P(uint32_t, u, 0x10e) &= 0xfffffffe;
    S193(u) &= 0xffef;
    S193(u) &= 0xfeff;
    P(uint8_t, u, 0x195) &= 0xf9;
    P(uint8_t, u, 0x177) = 0xff;
    P(uint32_t, u, 0x3e) &= 0xff7fffff;
    if (P(int16_t, u, 0xe6) >= 0)
        P(uint16_t, u, 0xea) = (uint16_t)P(int32_t, PP(uint8_t *, IP(uint8_t *, 0x1990), 0),
                                           P(int32_t, IP(uint8_t *, 0x1990), 0x2c) * P(int16_t, u, 0xe6) * 4 + 0x58);
    unit_path_suspend(id, 0, 0);
    if ((!NET || unit_is_local_u(u)) && P(int32_t, PP(uint8_t *, u, 0x32), 0x74) == 1 &&
        (P(uint32_t, u, 0x10e) >> 23 & 1))
        unit_order(id, 0x4a, 1, 0);
    if (P(int32_t, u, 0x10) >= 0xc && P(int32_t, u, 0x10) <= 0xf)
        group_attack(u, 0);
    unit_set_action(id, (S193(u) >> 2 & 1) ? 0x1f : 0x1e, 1, 0);
    if (P(int32_t, u, 0xc) >= 0x2c && P(int32_t, u, 0xc) <= 0x2f && (!NET || unit_is_local(id)))
        fn_100c6bd6(id, 3);
    unit_free_links(id & 0xffff);
}

/* 0x100dbcbb: unit `id` stops going for its target: a unit in a hold or chase
 * (+0x193 bit 2 or 3) gives back its path from its current vector on (or all of it, with
 * no path), and +0x1ab and +0x193 bits 2, 3, 5 and 6 are cleared */
void __cdecl unit_stop_attack(uint32_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (!u)
        return;
    if ((P(uint16_t, u, 0x193) >> 2 & 1) || (P(uint16_t, u, 0x193) >> 3 & 1))
        path_release(id, P(int16_t, u, 0x113) < 1 ? -1 : P(int16_t, u, 0x11b), 1, P(int16_t, u, 0x113) > 0);
    P(uint16_t, u, 0x1ab) = 0;
    P(uint16_t, u, 0x193) &= 0xfffb;
    P(uint16_t, u, 0x193) &= 0xfff7;
    P(uint16_t, u, 0x193) &= 0xffbf;
    P(uint16_t, u, 0x193) &= 0xffdf;
}

/* 0x100c6bd6: a unit's stance (+0x7e) asked to change: 2 (not from 1) and 3 (not from 0)
 * are taken, a local unit telling the others (0xc59: 1 or 0) when it changes; 4 only from
 * 1. The stance, or 0 for any other request. Not reached by a test. */
int32_t __cdecl unit_stance_set(uint32_t id, int32_t want)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (want == 2) {
        if (P(int32_t, u, 0x7e) != 1) {
            if (I(int32_t, 0x175) && unit_is_local(id) && P(int32_t, u, 0x7e) != 2)
                net_send_c59((uint16_t)id, 1);
            P(int32_t, u, 0x7e) = 2;
        }
    } else if (want == 3) {
        if (P(int32_t, u, 0x7e) != 0) {
            if (I(int32_t, 0x175) && unit_is_local(id) && P(int32_t, u, 0x7e) != 3)
                net_send_c59((uint16_t)id, 0);
            P(int32_t, u, 0x7e) = 3;
        }
    } else if (want == 4) {
        if (P(int32_t, u, 0x7e) == 1)
            P(int32_t, u, 0x7e) = 4;
    } else {
        return 0;
    }
    return P(int32_t, u, 0x7e);
}
