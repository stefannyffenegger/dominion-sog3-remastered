/* Game logic: a unit's repair icon (repairicon.c) */
#ifndef DOMINION_ISO_REPAIRICON_H
#define DOMINION_ISO_REPAIRICON_H

#include <stdint.h>

void __cdecl repair_icon_set(uint16_t id, int32_t kind, int32_t show, int32_t alt);
int32_t __cdecl repair_icon_is(int16_t slot, uint8_t frame);

#endif
