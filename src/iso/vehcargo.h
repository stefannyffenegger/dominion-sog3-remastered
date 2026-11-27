/* Game logic: the radar dots of the wells, a vehicle's cargo chains (vehcargo.c) */
#ifndef DOMINION_ISO_VEHCARGO_H
#define DOMINION_ISO_VEHCARGO_H

#include <stdint.h>

void __cdecl radar_redraw_wells(void);
int32_t __cdecl cargo_add(uint32_t vehicle, uint16_t unit);
int32_t __cdecl cargo_remove(uint32_t vehicle, uint16_t unit);
int32_t __cdecl cargo_queue_add(uint32_t vehicle, uint16_t unit);
int32_t __cdecl cargo_queue_remove(uint32_t vehicle, uint16_t unit);
int32_t __cdecl cargo_queue_call(uint32_t vehicle);
int32_t __cdecl cargo_queue_go(uint32_t vehicle);
int32_t __cdecl cargo_walk_to(uint32_t vehicle, uint32_t unit);
void __cdecl cargo_board(uint32_t vehicle, uint32_t unit);
void __cdecl cargo_unload(uint32_t vehicle, uint32_t unit);
int32_t __cdecl cargo_all_action(uint32_t vehicle);

#endif
