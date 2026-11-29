/* Game logic: the map editor's tile tools (tiletools.c) */
#ifndef DOMINION_ISO_TILETOOLS_H
#define DOMINION_ISO_TILETOOLS_H

#include <stdint.h>

int32_t __stdcall IsoBuildSuperTileC(uint8_t *iso, uint32_t res, int32_t tile, int32_t x, int32_t y, int32_t clear);
int32_t __stdcall IsoBuildTileHistogramFileC(uint8_t *iso, uint32_t name_id, uint32_t unused, int32_t shade);

#endif
