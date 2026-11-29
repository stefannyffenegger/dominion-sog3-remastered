/* Game logic: the build slots' progress (buildtick.c) */
#ifndef DOMINION_ISO_BUILDTICK_H
#define DOMINION_ISO_BUILDTICK_H

#include <stdint.h>

int32_t __cdecl build_slots_tick(void);
void __stdcall IsoCancelBuildC(uint8_t *iso, int32_t slot, int32_t player);
void __stdcall IsoSetTabsetC(uint8_t *iso, uint8_t tab);
void __cdecl sell_refund(uint32_t id, int32_t last, uint8_t player);
void __cdecl sell_worth(uint32_t id, int32_t *men, int32_t *mat);
int32_t __stdcall IsoInitIntfOptionsC(uint8_t *iso, uint32_t table, uint32_t states, uint32_t script);
void __stdcall IsoRecalcBuildInfoC(uint8_t *iso, uint32_t player);
int32_t __stdcall IsoInitEconomyTableC(uint8_t *iso, uint32_t table);
int32_t __stdcall IsoInitTechDependTablesC(uint8_t *iso, uint32_t sides, uint32_t needs, uint32_t third);
void __stdcall IsoSetTechLevelC(uint8_t *iso, int32_t player, uint8_t level);
int32_t __cdecl IsoUnitIsBuiltC(uint8_t *iso, uint32_t kind, int32_t player);
int32_t __cdecl IsoBuildingOnTabsetC(uint8_t *iso, int32_t player, int32_t slot);
int32_t __cdecl can_repair(uint8_t kind, uint8_t player);

#endif
