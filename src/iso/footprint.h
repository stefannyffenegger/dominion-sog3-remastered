/* Game logic: a structure's footprint on the map cells (footprint.c) */
#ifndef DOMINION_ISO_FOOTPRINT_H
#define DOMINION_ISO_FOOTPRINT_H

#include <stdint.h>

int32_t __stdcall IsoUpdateFootprintC(uint8_t *iso, uint32_t id, int32_t place, int32_t burn);
int32_t __stdcall IsoCheckFootprintC(uint8_t *iso, uint32_t type, int32_t x, uint32_t y, int32_t power,
                                     uint32_t player, int32_t unused, int32_t placing);

void __cdecl wall_unlink_at(int32_t x, uint32_t y);

int32_t __stdcall IsoUnitCanEnter(uint8_t *iso, uint32_t id);

int32_t __cdecl transpad_land(uint32_t id);

#endif
