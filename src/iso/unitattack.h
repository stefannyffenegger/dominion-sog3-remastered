/* Game logic: a unit going for its target (unitattack.c) */
#ifndef DOMINION_ISO_UNITATTACK_H
#define DOMINION_ISO_UNITATTACK_H

#include <stdint.h>

int32_t __cdecl unit_attack_move(uint32_t id, uint32_t tid);
int32_t __cdecl unit_engage(uint32_t id, uint32_t tid);

#endif
