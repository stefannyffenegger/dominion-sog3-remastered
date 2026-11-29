/* Game logic: whether a vehicle's patrol is still under way (patrolactive.c) */
#ifndef DOMINION_ISO_PATROLACTIVE_H
#define DOMINION_ISO_PATROLACTIVE_H

#include <stdint.h>

int32_t __cdecl patrol_active(uint8_t *u);
void __cdecl patrol_legs_plan(uint8_t *u);

#endif
