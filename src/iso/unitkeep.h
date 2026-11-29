/* Game logic: whether a unit goes on attacking its target (unitkeep.c) */
#ifndef DOMINION_ISO_UNITKEEP_H
#define DOMINION_ISO_UNITKEEP_H

#include <stdint.h>

int32_t __cdecl unit_keeps_target(uint32_t id);
uint16_t __cdecl unit_find_threat(uint16_t id, uint32_t player, int32_t range, int32_t mode, int32_t least, int32_t type,
                                  int32_t x, int32_t y);

#endif
