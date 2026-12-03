/* Game logic: a unit entering the map from its edge (unitenter.c) */
#ifndef DOMINION_ISO_UNITENTER_H
#define DOMINION_ISO_UNITENTER_H

#include <stdint.h>

int32_t __cdecl entry_cell_taken(uint8_t *u, int32_t x, uint32_t y);
void __cdecl unit_entry_point(uint32_t id, int16_t *from, int16_t *to, int16_t *then);
uint8_t __cdecl leg_direction_i(int32_t x1, int32_t y1, int32_t x2, int32_t y2);

#endif
