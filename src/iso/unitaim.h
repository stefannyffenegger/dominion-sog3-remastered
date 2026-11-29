/* Game logic: a unit's distance to another and its facing towards its target (unitaim.c) */
#ifndef DOMINION_ISO_UNITAIM_H
#define DOMINION_ISO_UNITAIM_H

#include <stdint.h>

int32_t __cdecl unit_within(uint32_t id, uint32_t other, uint32_t times);
int32_t __cdecl unit_aim_target(uint32_t id, int32_t *want, int32_t slack);
int32_t __cdecl facing_turn(int32_t from, int32_t to, int32_t fast);

#endif
