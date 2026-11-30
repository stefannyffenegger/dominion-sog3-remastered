/* Game logic: whether a vehicle's patrol still ends somewhere it can go (patrolend.c) */
#ifndef DOMINION_ISO_PATROLEND_H
#define DOMINION_ISO_PATROLEND_H

#include <stdint.h>

int32_t __cdecl vehicle_patrol_check(uint8_t *u);
int32_t __cdecl patrol_end_free(uint8_t *u, int32_t x, int32_t y, uint32_t dir);
int32_t __cdecl patrol_is_ours(uint8_t *u);
int32_t __cdecl patrols_cross(uint8_t *u, uint8_t *o);
int32_t __cdecl vehicle_legs_meet(uint8_t *u, float *a0, float *a1, float ulen, int32_t i, uint8_t *o, float *b0,
                                  float *b1, float olen, int32_t j);
void __cdecl patrol_redo(uint8_t *u);

void __cdecl unit_patrol_redo(int16_t id);

#endif
