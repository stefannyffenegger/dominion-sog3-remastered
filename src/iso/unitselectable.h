/* Game logic: whether a unit can be selected (unitselectable.c) */
#ifndef DOMINION_ISO_UNITSELECTABLE_H
#define DOMINION_ISO_UNITSELECTABLE_H

#include <stdint.h>

int32_t __cdecl unit_selectable(uint32_t id);
uint32_t __cdecl unit_repairing(uint16_t id);

#endif
