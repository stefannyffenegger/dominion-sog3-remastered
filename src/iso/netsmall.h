/* Game logic: small network messages (netsmall.c) */
#ifndef DOMINION_ISO_NETSMALL_H
#define DOMINION_ISO_NETSMALL_H

#include <stdint.h>

uint32_t __cdecl net_send_player_res(uint32_t a, uint32_t b, uint32_t c, uint8_t d);
uint32_t __cdecl net_send_msg_c3d(uint16_t id);
uint32_t __cdecl net_send_main_plant(uint16_t id);
uint32_t __cdecl net_send_msg_c5f(uint16_t id, uint8_t v);
uint32_t __cdecl net_send_c42(uint16_t id, uint32_t v);
uint32_t __cdecl net_send_c43(uint16_t a, uint16_t b, uint32_t v, uint16_t w);
uint32_t __cdecl net_send_ally_offer(uint8_t a, uint8_t b);
uint32_t __cdecl net_send_ally_break(uint8_t a, uint8_t b);
uint32_t __cdecl net_send_ally_accept(uint8_t a, uint8_t b);
uint32_t __cdecl net_send_change_player(uint16_t id, uint8_t player);
void __cdecl net_send_c4e(uint16_t id);
uint32_t __cdecl net_send_c56(uint16_t id, const int32_t *a, const int32_t *b, uint32_t v);
uint32_t __cdecl net_send_c59(uint16_t id, uint8_t v);
uint32_t __cdecl net_send_c5e(uint8_t v, uint16_t id);
uint32_t __cdecl net_send_c40(uint16_t id, uint8_t v);

#endif
