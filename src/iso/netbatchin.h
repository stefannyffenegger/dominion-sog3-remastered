/* Multiplayer: the host's batches of health changes and kills arriving (netbatchin.c) */
#ifndef DOMINION_ISO_NETBATCHIN_H
#define DOMINION_ISO_NETBATCHIN_H

#include <stdint.h>

uint32_t __cdecl net_receive_health(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_receive_kills(uint8_t *iso, int32_t from, const uint8_t *m);

#endif
