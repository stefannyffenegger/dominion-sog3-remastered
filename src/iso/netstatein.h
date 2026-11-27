/* Multiplayer: a unit's state arriving, a unit let go (netstatein.c) */
#ifndef DOMINION_ISO_NETSTATEIN_H
#define DOMINION_ISO_NETSTATEIN_H

#include <stdint.h>

uint32_t __cdecl net_receive_unit_state(uint8_t *iso, int32_t from, const uint8_t *m);
void __cdecl net_send_release(uint16_t id);
uint32_t __cdecl net_receive_release(uint8_t *iso, int32_t from, const uint8_t *m);

#endif
