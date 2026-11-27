/* Multiplayer: transports, cargo and a unit's attack target (netcargo.c) */
#ifndef DOMINION_ISO_NETCARGO_H
#define DOMINION_ISO_NETCARGO_H

#include <stdint.h>

uint32_t __cdecl net_send_transport(uint16_t id, const uint32_t *pos, uint8_t arg, uint32_t time);
uint32_t __cdecl net_receive_transport(uint32_t unused, int32_t from, const uint8_t *m);
void __cdecl net_send_cargo(uint16_t id, uint16_t other, uint8_t kind);
uint32_t __cdecl net_receive_cargo(uint32_t unused, int32_t from, const uint8_t *m);
void __cdecl net_send_attack(uint16_t id, uint16_t target, uint8_t flags);
uint32_t __cdecl net_receive_attack(uint32_t unused, int32_t from, const uint8_t *m);
void __cdecl net_send_fire(uint16_t id, uint16_t target, uint32_t unused3, uint32_t unused4, uint8_t flags);
uint32_t __cdecl net_receive_fire(uint32_t unused, int32_t from, const uint8_t *m);

#endif
