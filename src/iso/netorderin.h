/* Multiplayer: another player's unit orders arriving (netorderin.c) */
#ifndef DOMINION_ISO_NETORDERIN_H
#define DOMINION_ISO_NETORDERIN_H

#include <stdint.h>

#pragma pack(push, 1)
typedef struct {
    uint32_t serial;    /* the unit's +0x149 */
    uint8_t order;
    uint16_t id, x, y;
    uint8_t facing;     /* +0x79 */
    uint32_t a, b;
} OrderInMsg;           /* 20 bytes, as net_send_order sends it */
#pragma pack(pop)

uint32_t __cdecl net_receive_order(uint32_t unused, const OrderInMsg *m);
uint32_t __cdecl net_order_plain(uint32_t id, uint32_t order, uint32_t serial);

#endif
