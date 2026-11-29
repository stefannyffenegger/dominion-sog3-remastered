/* Game logic: which AI squad to send, a target near a unit (squadpick.c) */
#ifndef DOMINION_ISO_SQUADPICK_H
#define DOMINION_ISO_SQUADPICK_H

#include <stdint.h>

int32_t __cdecl squad_pick_attack(uint32_t player, int32_t reserve, int32_t any);
int32_t __cdecl squad_pick_with(uint32_t player, uint32_t type);
int32_t __cdecl sector_enemy_near(int32_t id, uint32_t player);
int32_t __cdecl target_find(int32_t t, uint32_t player, int32_t range, int32_t mode, int32_t type, int32_t a,
                            int32_t b);

int32_t __cdecl sector_best_enemy(int32_t sector, uint32_t player);
int32_t __cdecl target_pick(int32_t s, int32_t want, int32_t squad);

#endif
