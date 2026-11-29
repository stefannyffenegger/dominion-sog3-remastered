/* Multiplayer: the host's batches of health changes and kills (netbatch.c) */
#ifndef DOMINION_ISO_NETBATCH_H
#define DOMINION_ISO_NETBATCH_H

#include <stdint.h>

uint32_t __cdecl net_batch_health(uint32_t id, uint8_t mode);
uint32_t __cdecl net_batch_kill(uint32_t id, uint8_t a, uint8_t b, uint8_t mode);
uint32_t __cdecl net_send_defeat(uint32_t player, uint8_t how, int32_t drop);
uint32_t __cdecl net_send_wall(uint16_t a, uint16_t b, uint32_t how);

#endif
