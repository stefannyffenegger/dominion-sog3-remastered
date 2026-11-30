/* Game logic: the second unit state machine (vehstate.c) */
#ifndef DOMINION_ISO_VEHSTATE_H
#define DOMINION_ISO_VEHSTATE_H

#include <stdint.h>

void __cdecl unit_ai_state2(uint32_t id);

int32_t __cdecl vehicle_burst_step(uint8_t *u, uint8_t *type);

#endif
