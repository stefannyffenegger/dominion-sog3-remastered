/* Game logic: patrol leg geometry (patrolgeom.c) */
#ifndef DOMINION_ISO_PATROLGEOM_H
#define DOMINION_ISO_PATROLGEOM_H

#include <stdint.h>

int32_t __cdecl leg_side(float *a, float *b, uint8_t dir);
void __cdecl leg_widen(uint8_t dir, float *a, float *b);

#endif
