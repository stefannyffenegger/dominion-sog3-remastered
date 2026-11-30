/* Game logic: the players' scores and the score table (scoretable.c) */
#ifndef DOMINION_ISO_SCORETABLE_H
#define DOMINION_ISO_SCORETABLE_H

#include <stdint.h>

void __cdecl stats_update(int32_t force);
void __stdcall IsoUpdateScoreTableC(uint8_t *iso, uint32_t what, uint32_t res);

#endif
