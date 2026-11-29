/* Game logic: a unit boarding another (boardact.c) */
#ifndef DOMINION_ISO_BOARDACT_H
#define DOMINION_ISO_BOARDACT_H

#include <stdint.h>

int32_t __cdecl board_approach(uint32_t id, uint32_t target);
int32_t __cdecl board_arrive(uint32_t id, uint32_t target);

#endif
