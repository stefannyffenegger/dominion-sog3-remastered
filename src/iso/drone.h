/* Game logic: the developers' test drone (drone.c) */
#ifndef DOMINION_ISO_DRONE_H
#define DOMINION_ISO_DRONE_H

#include <stdint.h>

void __cdecl IsoCreateDroneC(uint8_t *iso, int32_t path);
void __cdecl IsoDestroyDroneC(uint8_t *iso);
void __cdecl IsoSetDroneTypeC(uint8_t *iso, uint32_t kind, int32_t x, uint32_t y);

#endif
