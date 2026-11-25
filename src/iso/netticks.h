/* Multiplayer: the host's heartbeat to the players (netticks.c) */
#ifndef DOMINION_ISO_NETTICKS_H
#define DOMINION_ISO_NETTICKS_H

#include <stdint.h>

uint32_t __cdecl net_send_first_turn(void);
uint32_t __cdecl net_send_ticks(void);

#endif
