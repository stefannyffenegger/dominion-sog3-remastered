/* Game logic: who holds a sector, held key terrain, safe places to meet (rendezvous.c) */
#ifndef DOMINION_ISO_RENDEZVOUS_H
#define DOMINION_ISO_RENDEZVOUS_H

#include <stdint.h>

int32_t __cdecl sector_balance(int32_t sector, uint8_t player);
int32_t __cdecl sector_held(int32_t sector, uint8_t player);
uint32_t __cdecl sector_flag(int32_t sector, uint8_t player);
int32_t __cdecl kt_nearest_held(uint16_t id, int32_t elsewhere);
int32_t __cdecl sector_with_room(int32_t sector, uint32_t limit);
int32_t __cdecl pick_rendezvous(int32_t id, int32_t kt_first, uint32_t limit);
int32_t __cdecl sector_distance(int32_t a, int32_t b, uint32_t sector);

#endif
