/* Multiplayer: players ready, and the table checksums against cheating (netready.c) */
#ifndef DOMINION_ISO_NETREADY_H
#define DOMINION_ISO_NETREADY_H

#include <stdint.h>

uint32_t __cdecl net_receive_player_ready(uint32_t unused, int32_t from, const uint8_t *m);
int __cdecl net_send_table_sums(void);
uint32_t __cdecl net_receive_table_sums(uint32_t unused, int32_t from, const uint8_t *m);

#endif
