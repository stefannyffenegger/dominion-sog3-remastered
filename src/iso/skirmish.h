/* Ours (Phase 2): skirmish, a match against computer players (skirmish.c) */
#ifndef DOMINION_ISO_SKIRMISH_H
#define DOMINION_ISO_SKIRMISH_H

#include <stdint.h>

void __cdecl skirmish_place_starts(void);
void __cdecl skirmish_ai_turn(int32_t p);
int32_t __cdecl skirmish_active(void); /* this game is a skirmish */

#endif
