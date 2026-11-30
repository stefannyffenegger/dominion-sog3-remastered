/* Game logic: a unit's colours (unitcolor.c) */
#ifndef DOMINION_ISO_UNITCOLOR_H
#define DOMINION_ISO_UNITCOLOR_H

#include <stdint.h>

void __stdcall unit_color_change(uint8_t *iso, uint32_t id, uint32_t color, int32_t look);
void __cdecl sprite_color_set(uint32_t s, uint32_t color, int32_t kind, int32_t extra, int32_t look);

void __cdecl IsoTogglePlayerColorModeC(uint8_t *iso);

void __stdcall change_colour(uint8_t *iso, uint32_t player, int32_t colour);

#endif
