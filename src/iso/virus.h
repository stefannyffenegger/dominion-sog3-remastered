/* Game logic: viruses in structures (virus.c) */
#ifndef DOMINION_ISO_VIRUS_H
#define DOMINION_ISO_VIRUS_H

#include <stdint.h>

void __cdecl virus_implant(uint32_t by, uint32_t id, int32_t direct);
int32_t __cdecl engineer_use(uint8_t player, uint32_t id);

void __cdecl IsoInstantVirusC(uint8_t *iso);

int32_t __cdecl unit_enter_building(uint32_t by, uint32_t id);

#endif
