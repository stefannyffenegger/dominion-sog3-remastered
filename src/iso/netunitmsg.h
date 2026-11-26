/* Multiplayer: a new unit, a unit's facing and order to the other players (netunitmsg.c) */
#ifndef DOMINION_ISO_NETUNITMSG_H
#define DOMINION_ISO_NETUNITMSG_H

#include <stdint.h>

uint32_t __cdecl net_send_face(uint32_t id, uint32_t unused, uint8_t dir);
uint32_t __cdecl net_send_new_unit(uint16_t id, uint32_t player, uint8_t kind, uint8_t a4, uint16_t x, uint16_t y,
                                   uint8_t a7, uint32_t a8, uint8_t level, uint32_t flags);
uint32_t __cdecl net_send_order(uint32_t id, uint8_t order, uint32_t a, uint32_t b);

#endif
