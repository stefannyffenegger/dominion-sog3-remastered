/* Game logic: a match won or lost, a player's name, alliances (playerset.c) */
#ifndef DOMINION_ISO_PLAYERSET_H
#define DOMINION_ISO_PLAYERSET_H

#include <stdint.h>

int __cdecl game_over(uint32_t won, uint8_t out);
int __cdecl IsoSetPlayerName(void *iso, int32_t player, uint32_t id);
int __cdecl IsoSetAlliance(void *iso, uint32_t a, uint32_t b, int32_t allied, int32_t share);

void __cdecl set_fog(uint32_t player, uint32_t mode);

void __cdecl ally_fog_uncover(uint32_t player);
void __cdecl IsoUncoverSectorGridC(uint8_t *iso, int32_t s);

#endif
