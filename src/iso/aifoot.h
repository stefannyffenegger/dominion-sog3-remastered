/* Game logic: generating the AI's building placements (aifoot.c) */
#ifndef DOMINION_ISO_AIFOOT_H
#define DOMINION_ISO_AIFOOT_H

#include <stdint.h>

void __cdecl sight_mark(uint8_t player, int32_t x, uint32_t y, int16_t radius, int32_t set);
int32_t __stdcall ai_footprints(uint8_t *iso);

#endif
