/* Game logic: what comes out of a destroyed unit (eject.c) */
#ifndef DOMINION_ISO_EJECT_H
#define DOMINION_ISO_EJECT_H

#include <stdint.h>

int32_t __cdecl unit_eject(uint32_t id, int32_t unused);

void __cdecl unit_place_out(uint32_t id, uint32_t dir, int32_t rings, int32_t a9);
void __cdecl IsoDetonateSelectionC(uint8_t *iso);
uint32_t __cdecl IsoAddReinforcementC(uint8_t *iso, uint32_t player, uint32_t kind, uint32_t a4, int32_t x, int32_t y,
                                      uint32_t facing, int32_t inside, uint16_t plant, int16_t a10, int16_t a11);

void __cdecl unit_in_plant(uint32_t id);

#endif
