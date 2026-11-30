/* Game logic: a unit being replaced by another in place (unitbusy.c) */
#ifndef DOMINION_ISO_UNITBUSY_H
#define DOMINION_ISO_UNITBUSY_H

#include <stdint.h>

int32_t __cdecl unit_busy(uint32_t id);

void __cdecl unit_show(uint8_t *u, int32_t show);

#endif
