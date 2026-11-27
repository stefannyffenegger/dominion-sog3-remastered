/* Multiplayer: a player leaving the game (netleave.c) */
#ifndef DOMINION_ISO_NETLEAVE_H
#define DOMINION_ISO_NETLEAVE_H

#include <stdint.h>

uint32_t __cdecl net_player_left(int32_t player);
uint32_t __cdecl net_player_dropped(int32_t player);

#endif
