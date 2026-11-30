/* Game logic: placing a bridge (bridgeadd.c) */
#ifndef DOMINION_ISO_BRIDGEADD_H
#define DOMINION_ISO_BRIDGEADD_H

#include <stdint.h>

uint32_t __cdecl bridge_add(uint32_t player, uint32_t kind, uint32_t a3, int32_t x, uint32_t y, uint32_t dir,
                            uint32_t placed, int32_t time, uint32_t level, uint32_t a10, int32_t next, int32_t len,
                            int32_t prev, int32_t a14, int32_t want);

uint32_t __stdcall IsoCheckBridgeFootprint(uint8_t *iso, uint32_t type, int32_t x, uint32_t y, int32_t power,
                                           uint32_t player, int32_t *dir, int32_t placing);

#endif
