/* Multiplayer: starting a network match (netstart.c) */
#ifndef DOMINION_ISO_NETSTART_H
#define DOMINION_ISO_NETSTART_H

#include <stdint.h>

uint32_t __cdecl net_send_start_positions(uint32_t *msg);
uint32_t __cdecl net_receive_start_positions(uint8_t *iso, int32_t from, const uint8_t *msg);
uint32_t __cdecl net_send_ready(void);
uint32_t __cdecl net_receive_ready(uint8_t *iso, int32_t player, const uint32_t *msg);
uint32_t __cdecl net_started(uint8_t *iso, int32_t from, const uint32_t *msg);
uint32_t __cdecl net_start(uint8_t *iso, int32_t from, const uint32_t *msg);

#endif
