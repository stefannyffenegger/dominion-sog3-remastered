/* Multiplayer: upgrades and sales arriving, a unit's state to the others (netsellin.c) */
#ifndef DOMINION_ISO_NETSELLIN_H
#define DOMINION_ISO_NETSELLIN_H

#include <stdint.h>

#pragma pack(push, 1)
typedef struct {
    uint32_t tick;
    uint16_t id;
} SellMsg;              /* 6 bytes */
#pragma pack(pop)

uint32_t __cdecl net_receive_upgrade(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_receive_sell_request(uint8_t *iso, int32_t from, SellMsg *m);
uint32_t __cdecl net_receive_sell(uint8_t *iso, int32_t from, const SellMsg *m);
void __cdecl net_send_unit_state(uint16_t id);

#endif
