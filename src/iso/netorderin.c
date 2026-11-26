/* The game logic, 0x100391e7-0x10039444: in a network game, another player's unit orders
 * arriving. Each order has a receiver in the original's table at 0x10136614 (8 bytes per
 * order); most take the plain one below. */
#include "iso_core.h"
#include "netorderin.h"

#define unit_is_local ORIG(int(__cdecl *)(uint32_t), 0x10010a60)
#define unit_order ORIG(void(__cdecl *)(uint32_t, uint32_t, int32_t, int32_t), 0x1009cc91)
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
