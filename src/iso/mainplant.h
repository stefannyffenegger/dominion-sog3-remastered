/* Game logic: a player's main plant (mainplant.c) */
#ifndef DOMINION_ISO_MAINPLANT_H
#define DOMINION_ISO_MAINPLANT_H

#include <stdint.h>

void __cdecl main_plant_set(uint32_t id, int32_t send, uint32_t player);

void __cdecl unit_set_flag1a(uint32_t id, int32_t send, uint32_t on);
void __cdecl unit_set_d6f9(uint32_t id, int32_t send);

#endif
