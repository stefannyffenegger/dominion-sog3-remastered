/* Game logic: a unit starting to board another (unitboard.c) */
#ifndef DOMINION_ISO_UNITBOARD_H
#define DOMINION_ISO_UNITBOARD_H

#include <stdint.h>

int32_t __cdecl board_start(uint32_t id, uint32_t target, int32_t enter, int32_t time, int32_t unused);
int32_t __cdecl unit_leave_vehicle(uint32_t id, uint16_t carrier, int16_t x, int16_t y, uint32_t time);

#endif
