/* The game logic, 0x1007117a-0x100721b0: the radar dots of the claimed wells, and a
 * vehicle's cargo. A vehicle (its type's +0xe0 capacity not 0) keeps two chains of unit ids:
 * the units aboard (+0xf6 next, +0xf8 previous) and the units on their way in (+0xfa next,
 * +0xfc previous). A unit's +0xf4 is its vehicle, +0xf3 of the vehicle the space taken and
 * +0xe4 of a unit's type the space it needs; +0x1cb is a unit's own id. A chain walk stops at
 * id 0, an id of 2000 or more, or a missing unit.
 *
 * Several of these pass unit ids whose upper 16 bits the original left as they were on its
 * stack; ours are 0. */
#include "iso_core.h"
#include "radarmap.h"
#include "debugtime.h"
#include "vehcargo.h"

#define unit_set_action ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int), 0x1009cf5b)
#define unit_order ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int), 0x1009cc91)
#define unit_set_target ORIG(void(__cdecl *)(uint32_t, int), 0x100dcabd)
#define unit_cmd_3000 ORIG(void(__cdecl *)(uint32_t), 0x100dbe86)
#define net_delay ORIG(int32_t(__cdecl *)(void), 0x1003f390)
#define unit_is_local ORIG(int(__cdecl *)(uint32_t), 0x10010a60)
#define formation_spot                                                                             \
    ORIG(void(__cdecl *)(uint32_t, uint32_t, int32_t, int, int32_t *, int32_t *, int32_t *, int, int), 0x100ba61f)
#define unit_move_order                                                                            \
    ORIG(int32_t(__cdecl *)(uint32_t, int32_t, int32_t, uint32_t, uint32_t, int, int32_t, int, int, uint32_t), 0x100b4ba4)
#define net_send_cargo ORIG(void(__cdecl *)(uint16_t, uint16_t, uint8_t), 0x10040706)
#define unit_leave_vehicle ORIG(int32_t(__cdecl *)(uint32_t, uint16_t, int16_t, int16_t, uint32_t), 0x100ba274)

#define UNIT(id) (I(uint8_t **, ISO_UNITS)[(id) & 0xffff])
#define CAPACITY(u) P(int32_t, P(uint8_t *, u, 0x32), 0xe0)
#define SIZE(u) P(int32_t, P(uint8_t *, u, 0x32), 0xe4)
#define NET I(int32_t, 0x175)

static int in_chain(uint16_t id) { return id && id < 2000 && UNIT(id); }

/* 0x1007117a: redraws the radar dots of the wells (iso+0x1097, 0x2b bytes each) in state 2
 * (+0x14), so their colours follow a change of alliances */
void __cdecl radar_redraw_wells(void)
{
    for (int32_t k = 0; k < 0x28; k++) {
        uint8_t *w = g_iso + k * 0x2b + 0x1097;
        if (P(uint8_t, w, 0x14) == 2)
            radar_plot_object(w, 0, 1);
    }
}

/* 0x10071200: puts `unit` at the end of the vehicle's units aboard. 0 without either unit
 * or when the vehicle carries nothing */
int32_t __cdecl cargo_add(uint32_t vehicle, uint16_t unit)
{
    uint8_t *v = UNIT(vehicle), *c = UNIT(unit);
    if (!v || !c || !CAPACITY(v))
        return 0;
    uint16_t last = P(uint16_t, v, 0x1cb);
    for (uint16_t k = P(uint16_t, v, 0xf6); in_chain(k); k = P(uint16_t, UNIT(k), 0xf6))
        last = k;
    P(uint16_t, UNIT(last), 0xf6) = unit;
    P(uint16_t, c, 0xf8) = last;
    P(uint16_t, c, 0xf6) = 0;
    P(uint16_t, c, 0xf4) = P(uint16_t, v, 0x1cb);
    return 1;
}

/* 0x10071354: takes `unit` out of the vehicle's units aboard (its target cleared, both its
 * chains' links emptied). 0 when it is not aboard */
int32_t __cdecl cargo_remove(uint32_t vehicle, uint16_t unit)
{
    uint8_t *v = UNIT(vehicle), *c = UNIT(unit);
    if (!v || !c || !CAPACITY(v))
        return 0;
    uint16_t k = P(uint16_t, v, 0xf6);
    int found = k == unit;
    while (!found && in_chain(k)) {
        k = P(uint16_t, UNIT(k), 0xf6);
        found = k == unit;
    }
    if (!found)
        return 0;
    uint16_t prev = P(uint16_t, c, 0xf8), next = P(uint16_t, c, 0xf6);
    P(uint16_t, c, 0xf4) = 0;
    unit_set_target(unit, 0);
    P(uint16_t, c, 0xf8) = 0;
    P(uint16_t, c, 0xf6) = 0;
    P(uint16_t, c, 0xfc) = 0;
    P(uint16_t, c, 0xfa) = 0;
    if (UNIT(prev))
        P(uint16_t, UNIT(prev), 0xf6) = next;
    if (UNIT(next))
        P(uint16_t, UNIT(next), 0xf8) = prev;
    return 1;
}

/* 0x100715b7: puts `unit` at the end of the units on their way in, when the space they need
 * (summed in a byte) is below the vehicle's capacity. 1 also when it is already there */
int32_t __cdecl cargo_queue_add(uint32_t vehicle, uint16_t unit)
{
    uint8_t *v = UNIT(vehicle), *c = UNIT(unit);
    if (!v || !c || !CAPACITY(v))
        return 0;
    uint8_t need = 0;
    uint16_t last = P(uint16_t, v, 0x1cb);
    for (uint16_t k = P(uint16_t, v, 0xfa); in_chain(k); k = P(uint16_t, UNIT(k), 0xfa)) {
        if (k == unit)
            return 1;
        need = (uint8_t)(need + SIZE(UNIT(k)));
        last = k;
    }
    if ((int32_t)need >= CAPACITY(v))
        return 0;
    P(uint16_t, UNIT(last), 0xfa) = unit;
    P(uint16_t, c, 0xfc) = last;
    P(uint16_t, c, 0xfa) = 0;
    return 1;
}

/* 0x10071766: takes `unit` out of the units on their way in. When it was the last of them
 * (the space of all of them, summed in a short, not more than its own), the vehicle stops
 * waiting: kinds 'F' and 'G' (+0x147) get order 0x48, then action 0x1e, +0x2d 4 and bit 0 of
 * +0x112 cleared. 0 when it was not on its way in */
int32_t __cdecl cargo_queue_remove(uint32_t vehicle, uint16_t unit)
{
    uint8_t *v = UNIT(vehicle), *c = UNIT(unit);
    if (!v || !c || !CAPACITY(v))
        return 0;
    int16_t need = 0;
    uint16_t k = P(uint16_t, v, 0xfa);
    int found = unit == k;
    while (in_chain(k)) {
        need = (int16_t)(need + SIZE(UNIT(k)));
        k = P(uint16_t, UNIT(k), 0xfa);
        if (!found)
            found = unit == k;
    }
    if (!found)
        return 0;
    uint16_t prev = P(uint16_t, c, 0xfc), next = P(uint16_t, c, 0xfa);
    P(uint16_t, c, 0xfc) = 0;
    P(uint16_t, c, 0xfa) = 0;
    if (UNIT(prev))
        P(uint16_t, UNIT(prev), 0xfa) = next;
    if (UNIT(next))
        P(uint16_t, UNIT(next), 0xfc) = prev;
    P(uint16_t, c, 0xf4) = 0;
    if (P(uint16_t, v, 0xf4) == unit)
        P(uint16_t, v, 0xf4) = 0;
    if ((int32_t)need - SIZE(c) <= 0) {
        if (P(uint8_t, v, 0x147) == 'F' || P(uint8_t, v, 0x147) == 'G')
            unit_order(vehicle, 0x48, 1, 0);
        unit_set_action(vehicle, 0x1e, 1, 0);
        P(uint8_t, v, 0x2d) = 4;
        P(uint8_t, v, 0x112) &= 0xfe;
        iso_debug_print();
    }
    return 1;
}

/* 0x10071aa7: sends command 0x3000 to each unit on its way in that has neither bit 4 nor
 * bit 5 of +0x10e set. 0 when some had; 1 otherwise and without a vehicle */
int32_t __cdecl cargo_queue_call(uint32_t vehicle)
{
    uint8_t *v = UNIT(vehicle);
    int32_t all = 1;
    if (!v || !CAPACITY(v))
        return 1;
    uint16_t k = P(uint16_t, v, 0xfa);
    while (in_chain(k)) {
        uint8_t *c = UNIT(k);
        uint16_t id = k;
        k = P(uint16_t, c, 0xfa);
        if (!(P(uint32_t, c, 0x10e) >> 4 & 1) && !(P(uint32_t, c, 0x10e) >> 5 & 1))
            unit_cmd_3000(id);
        else
            all = 0;
    }
    return all;
}

/* 0x10071bc0: the units on their way in head for the vehicle (target and +0xf4). Where this
 * machine runs them (always outside network games), they get action 0x32 and a start time
 * (+0x199) of now plus the network delay, 5 more ticks each. 1 when there were any */
int32_t __cdecl cargo_queue_go(uint32_t vehicle)
{
    uint8_t *v = UNIT(vehicle);
    if (!v || !CAPACITY(v))
        return 0;
    int16_t n = 0;
    uint16_t delay = 0;
    for (uint16_t k = P(uint16_t, v, 0xfa); in_chain(k); k = P(uint16_t, UNIT(k), 0xfa)) {
        if (!NET || unit_is_local(vehicle)) {
            unit_set_action(k, 0x32, 1, 0);
            int32_t d = net_delay();
            P(uint32_t, UNIT(k), 0x199) = I(uint32_t, 0x17dd) + d + delay;
            delay += 5;
        }
        unit_set_target(k, (uint16_t)vehicle);
        P(uint16_t, UNIT(k), 0xf4) = (uint16_t)vehicle;
        n++;
    }
    return n != 0;
}

/* 0x10071d66: sends `unit` to a spot of a formation 8 above the vehicle. 1 also for a unit
 * another machine runs; 0 when the move fails */
int32_t __cdecl cargo_walk_to(uint32_t vehicle, uint32_t unit)
{
    uint8_t *v = UNIT(vehicle), *c = UNIT(unit);
    if (NET && !unit_is_local(unit))
        return 1;
    if (!v || !c || !CAPACITY(v))
        return 0;
    int32_t x = P(int16_t, v, 0x52), y = P(int16_t, v, 0x54) - 8, z = 0;
    formation_spot(unit, 3, 1, 5, &x, &y, &z, 0, 0);
    return unit_move_order(unit, (int16_t)x, (int16_t)y, 2, 0, 0, 1, 0, 0, 0) != 0;
}

/* 0x10071e81: `unit` gets aboard: its space is added to the vehicle's (a byte), it gets
 * action 0x1e and moves from the units on their way in to the units aboard */
void __cdecl cargo_board(uint32_t vehicle, uint32_t unit)
{
    uint8_t *v = UNIT(vehicle), *c = UNIT(unit);
    if (!v || !c || !CAPACITY(v))
        return;
    P(uint8_t, v, 0xf3) = (uint8_t)(P(uint8_t, v, 0xf3) + SIZE(c));
    unit_set_action(unit, 0x1e, 1, 0);
    cargo_queue_remove(vehicle, (uint16_t)unit);
    cargo_add(vehicle, (uint16_t)unit);
}

/* 0x10071f48: `unit` gets off: in network games the machine running the vehicle tells the
 * others. Its space is taken from the vehicle's (not below 0), it leaves the units aboard,
 * gets action 0x1e and steps out to a formation spot at the vehicle after the network
 * delay */
void __cdecl cargo_unload(uint32_t vehicle, uint32_t unit)
{
    uint8_t *v = UNIT(vehicle), *c = UNIT(unit);
    if (!v || !c || !CAPACITY(v))
        return;
    if (NET && unit_is_local(vehicle))
        net_send_cargo((uint16_t)unit, (uint16_t)vehicle, 3);
    if ((int32_t)P(uint8_t, v, 0xf3) - SIZE(c) < 0)
        P(uint8_t, v, 0xf3) = 0;
    else
        P(uint8_t, v, 0xf3) = (uint8_t)(P(uint8_t, v, 0xf3) - SIZE(c));
    cargo_remove(vehicle, (uint16_t)unit);
    unit_set_action(unit, 0x1e, 1, 0);
    int32_t x = P(int16_t, v, 0x52), y = P(int16_t, v, 0x54), z = 0;
    formation_spot(unit, 3, 1, 0, &x, &y, &z, 1, 1);
    int32_t d = net_delay();
    unit_leave_vehicle(unit, P(uint16_t, v, 0x1cb), (int16_t)x, (int16_t)y, I(uint32_t, 0x17dd) + d);
}

/* 0x100720d1: gives every unit aboard action 0x34. 1, or 0 without a vehicle */
int32_t __cdecl cargo_all_action(uint32_t vehicle)
{
    uint8_t *v = UNIT(vehicle);
    if (!v || !CAPACITY(v))
        return 0;
    for (uint16_t k = P(uint16_t, v, 0xf6); in_chain(k); k = P(uint16_t, UNIT(k), 0xf6))
        unit_set_action(k, 0x34, 1, 0);
    return 1;
}
