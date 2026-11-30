/* Game logic: cheat codes (cheats.c) */
#ifndef DOMINION_ISO_CHEATS_H
#define DOMINION_ISO_CHEATS_H

#include <stdint.h>

int32_t __stdcall IsoCheckCheatCodesC(uint8_t *iso, uint32_t var, uint32_t player);

void __cdecl cheat_all_buildings(uint8_t keep, uint8_t player);

#endif
