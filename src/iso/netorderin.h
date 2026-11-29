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
uint32_t __cdecl net_action_target_in(uint32_t id, uint32_t action, uint32_t time, uint16_t target, uint16_t a,
                                      uint16_t b);
uint32_t __cdecl net_order_moved(uint32_t id, uint32_t order, uint32_t serial, uint16_t x, uint16_t y,
                                 uint8_t facing, uint32_t a, int32_t b);
uint32_t __cdecl net_order_placed(uint32_t id, uint32_t order, uint32_t serial, uint16_t x, uint16_t y,
                                  uint8_t facing);
uint32_t __cdecl net_receive_ai_state(int32_t from, const uint8_t *m);
uint32_t __cdecl net_order_entered(uint32_t id, uint32_t order, uint32_t serial, uint16_t x, uint16_t y,
                                   uint8_t facing);

#endif
