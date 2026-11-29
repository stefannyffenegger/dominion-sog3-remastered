/* Game logic: drawing vehicles (vehdraw.c) */
#ifndef DOMINION_ISO_VEHDRAW_H
#define DOMINION_ISO_VEHDRAW_H

#include <stdint.h>

int32_t __cdecl veh_turret_tick(uint32_t id);
int32_t __cdecl veh_turret_dir(uint32_t id);
void __cdecl veh_offsets_set(uint32_t id, uint32_t unused, int32_t selected);
void __cdecl veh_draw(uint32_t id);

#endif
