/* Game logic: an aircraft unit's tick, its AI state, its sprites, landing pads (aircraft.c) */
#ifndef DOMINION_ISO_AIRCRAFT_H
#define DOMINION_ISO_AIRCRAFT_H

#include <stdint.h>

void __cdecl aircraft_tick(uint32_t id);
int32_t __cdecl aircraft_frame(uint32_t id);
void __cdecl aircraft_ai(uint32_t id);
int32_t __cdecl aircraft_cargo_centre(uint32_t id, int32_t *x, int32_t *y);
int32_t __cdecl aircraft_cargo_close(uint32_t id);
void __cdecl aircraft_sprite_update(uint32_t id);
int __stdcall IsoHoverPadAvailable(uint8_t *iso);
uint16_t __cdecl pad_find(uint32_t player, int32_t *x, int32_t *y, int32_t allied);
int32_t __cdecl pad_state(uint32_t unit);
uint32_t __cdecl pad_door(uint32_t unit, int32_t request, uint32_t pad);
void __cdecl pad_link(uint32_t unit, uint32_t pad, int32_t update);
int32_t __cdecl pad_door_step(uint32_t id);

void __cdecl aircraft_wait(uint32_t unit);
int32_t __cdecl free_cell_near(int32_t *x, uint32_t *y, int32_t ring);
int32_t __cdecl aircraft_to_cargo(uint32_t unit);

int32_t __cdecl aircraft_to_drop(uint32_t unit);

#endif
