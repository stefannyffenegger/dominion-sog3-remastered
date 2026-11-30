/* Game logic: a unit ending its attack (unitstand.c) */
#ifndef DOMINION_ISO_UNITSTAND_H
#define DOMINION_ISO_UNITSTAND_H

#include <stdint.h>

void __cdecl unit_end_attack(uint32_t id, int32_t clear);
void __cdecl unit_stop_attack(uint32_t id);

int32_t __cdecl unit_stance_set(uint32_t id, int32_t want);

#endif
