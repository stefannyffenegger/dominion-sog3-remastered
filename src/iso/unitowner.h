/* Game logic: a unit changing its owner (unitowner.c) */
#ifndef DOMINION_ISO_UNITOWNER_H
#define DOMINION_ISO_UNITOWNER_H

#include <stdint.h>

void __cdecl unit_change_player(uint32_t id, int16_t player, int32_t tell);

#endif
