/* Game logic: pausing a network game (netpause.c) */
#ifndef DOMINION_ISO_NETPAUSE_H
#define DOMINION_ISO_NETPAUSE_H

#include <stdint.h>

uint32_t __cdecl net_pause_request(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_pause_reply(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_pause_peer(uint8_t *iso, int32_t from, const uint8_t *m);

#endif
