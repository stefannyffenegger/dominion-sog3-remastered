/* The game logic, 0x10038a0b-0x10038dd0 and 0x100391e7-0x100397c4: in a network game,
 * another player's unit orders and actions arriving. Each order has a receiver in the
 * original's table at 0x10136614 (8 bytes per order; most take the plain one below), each
 * action one at 0x101368ac. */
#include "iso_core.h"
#include "netorderin.h"
#include "unitsettarget.h"
#include "unitstand.h"
#include "unitorder.h"

#define unit_is_local ORIG(int(__cdecl *)(uint32_t), 0x10010a60)
#define unit_order ORIG(void(__cdecl *)(uint32_t, uint32_t, int32_t, int32_t), 0x1009cc91)
#define aircraft_halt ORIG(void(__cdecl *)(uint32_t), 0x1008a1e1)
typedef uint32_t(__cdecl *OrderReceiver)(uint32_t id, uint32_t order, uint32_t serial, uint32_t x, uint32_t y,
                                         uint32_t facing, uint32_t a, uint32_t b);
#define ORDER_RECEIVER(o) G(OrderReceiver, 0x10136614 + (o) * 8)

_Static_assert(sizeof(OrderInMsg) == 0x14, "message size");

/* 0x100391e7: an order of a remote unit's (net_send_order), passed to its receiver; 0 for
 * a unit gone, dead or the local player's, or an order without a receiver. The first
 * argument (the sender) is unused.
 * original: the id, x and y go out with the message pointer's upper half; ours with zeros */
uint32_t __cdecl net_receive_order(uint32_t unused, const OrderInMsg *m)
{
    (void)unused;
    uint8_t *u = iso_unit(m->id);
    if (!u || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    if (unit_is_local(m->id))
        return 0;
    OrderReceiver r = ORDER_RECEIVER(m->order);
    if (!r)
        return 0;
    return r(m->id, m->order, m->serial, m->x, m->y, m->facing, m->a, m->b);
}

/* 0x1003934f: the plain receiver: a changed order is given to the unit, with its time
 * (+0x149) when the unit is not busy (+0x3e bit 22) or locked (' ', '!') */
uint32_t __cdecl net_order_plain(uint32_t id, uint32_t order, uint32_t serial)
{
    uint8_t *u = iso_unit((int)(id & 0xffff));
    if (P(uint8_t, u, 0x148) != (uint8_t)order) {
        if (!(P(uint32_t, u, U_FLAGS) >> 22 & 1) && P(uint8_t, u, 0x148) != ' ' && P(uint8_t, u, 0x148) != '!')
            P(uint32_t, u, 0x149) = serial;
        unit_order(id, order, 1, 0);
    }
    return 1;
}

/* 0x10038bde: the receiver of action 0x12 (attacking `target`): unless the host has no such
 * target, the unit's attack ends (an aircraft, types 0x30-0x37, halts instead) when it has
 * a target other than itself, it gets +0x183/+0x185, the target, the action and its time
 * (+0x199); +0xc2 and +0x18b are cleared first. 0 when refused, else 1. Not reached by a
 * test. */
uint32_t __cdecl net_action_target_in(uint32_t id, uint32_t action, uint32_t time, uint16_t target, uint16_t a,
                                      uint16_t b)
{
    if (!I(uint8_t **, ISO_UNITS)[target] && I(int32_t, 0x148))
        return 0;
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id & 0xffff];
    P(uint32_t, u, 0xc2) = 0;
    P(uint16_t, u, 0x18b) = 0;
    if (P(uint16_t, u, 0x17d) && P(uint16_t, u, 0x17d) != (id & 0xffff)) {
        if (P(int32_t, u, 0xc) < 0x30 || P(int32_t, u, 0xc) > 0x37)
            unit_end_attack(id, 1);
        else
            aircraft_halt(id);
    }
    P(uint16_t, u, 0x183) = a;
    P(uint16_t, u, 0x185) = b;
    unit_set_target(id, target);
    P(uint8_t, u, 0x197) = (uint8_t)action;
    P(uint32_t, u, 0x199) = time;
    unit_set_action(id, action, 1, 0);
    return 1;
}

/* 0x10039444: the receiver of orders that move the unit: as the plain one, but the unit
 * also takes the sender's place and facing, and with `b` +0x3e bit 16 and +0x10e bit 12.
 * Not reached by a test. */
uint32_t __cdecl net_order_moved(uint32_t id, uint32_t order, uint32_t serial, uint16_t x, uint16_t y,
                                 uint8_t facing, uint32_t a, int32_t b)
{
    (void)a;
    uint8_t *u = iso_unit((int)(id & 0xffff));
    if (P(uint8_t, u, 0x148) == (uint8_t)order)
        return 1;
    if (!(P(uint32_t, u, U_FLAGS) >> 22 & 1) && P(uint8_t, u, 0x148) != ' ' && P(uint8_t, u, 0x148) != '!')
        P(uint32_t, u, 0x149) = serial;
    P(uint16_t, u, 0x52) = x;
    P(uint16_t, u, 0x54) = y;
    P(uint8_t, u, 0x79) = facing;
    if (b) {
        P(uint32_t, u, U_FLAGS) |= 0x10000;
        P(uint32_t, u, 0x10e) |= 0x1000;
    }
    unit_order(id, order, 1, 0);
    return 1;
}

/* 0x1003961b: the receiver of an order given in place: the unit takes the sender's place,
 * facing and time, the order, and no target. Not reached by a test. */
uint32_t __cdecl net_order_placed(uint32_t id, uint32_t order, uint32_t serial, uint16_t x, uint16_t y,
                                  uint8_t facing)
{
    uint8_t *u = iso_unit((int)(id & 0xffff));
    P(uint16_t, u, 0x52) = x;
    P(uint16_t, u, 0x54) = y;
    P(uint8_t, u, 0x79) = facing;
    P(uint32_t, u, 0x149) = serial;
    unit_order(id, order, 1, 0);
    unit_set_target(id & 0xffff, 0);
    return 1;
}

/* 0x100396d1: as 0x1003961b, and the unit's target (+0x17d) becomes its plant (+0x9a)
 * first. Not reached by a test. */
uint32_t __cdecl net_order_entered(uint32_t id, uint32_t order, uint32_t serial, uint16_t x, uint16_t y,
                                   uint8_t facing)
{
    uint8_t *u = iso_unit((int)(id & 0xffff));
    P(uint16_t, u, 0x52) = x;
    P(uint16_t, u, 0x54) = y;
    P(uint8_t, u, 0x79) = facing;
    P(uint32_t, u, 0x149) = serial;
    P(uint16_t, u, 0x9a) = P(uint16_t, u, 0x17d);
    unit_order(id, order, 1, 0);
    unit_set_target(id & 0xffff, 0);
    return 1;
}

typedef uint32_t(__cdecl *ActionReceiver)(uint32_t id, uint32_t action, uint32_t time, uint32_t target, uint32_t a,
                                          uint32_t b, uint8_t facing, uint32_t plant, uint32_t v1, uint32_t v2,
                                          int32_t x, int32_t y);
#define ACTION_RECEIVER(a) G(ActionReceiver, 0x101368ac + (a) * 8)

/* 0x10038a0b (0xc2a, net_send_ai_state's message, from the sender): a remote unit's AI
 * state goes to the action's receiver (table 0x101368ac), with the target, the values and
 * the place. 0 for a unit gone, dying or this machine's, a target gone, or an action
 * without a receiver. The ids go out with the message pointer's upper half above them,
 * as in the original. */
uint32_t __cdecl net_receive_ai_state(int32_t from, const uint8_t *m)
{
    (void)from;
    uint16_t id = P(uint16_t, m, 5), target = P(uint16_t, m, 0xc);
    uint8_t *u = iso_unit(id);
    if (!u || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    uint32_t hi = (uint32_t)(uintptr_t)m & 0xffff0000;
    if (unit_is_local(hi | id))
        return 0;
    if (target && !iso_unit(target))
        return 0;
    ActionReceiver r = ACTION_RECEIVER(m[4]);
    if (!r)
        return 0;
    return r(hi | id, m[4], P(uint32_t, m, 0), hi | target, hi | P(uint16_t, m, 0xe), hi | P(uint16_t, m, 0x10), m[0x12],
             hi | P(uint16_t, m, 0x13), P(uint32_t, m, 0x15), P(uint32_t, m, 0x19), P(int16_t, m, 7), P(int16_t, m, 9));
}
