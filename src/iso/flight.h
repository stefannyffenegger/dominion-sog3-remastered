/* Game logic: an aircraft's flight record (flight.c) */
#ifndef DOMINION_ISO_FLIGHT_H
#define DOMINION_ISO_FLIGHT_H

#include <stdint.h>

uint8_t *__cdecl flight_alloc(uint32_t unit);
void __cdecl flight_reset(uint32_t unit);
void __cdecl flight_set_speed_from_type(uint32_t unit);
void __cdecl flight_head_home(uint32_t unit);
void __cdecl flight_set_b0(uint8_t *r, int32_t v);
void __cdecl flight_set_turn(uint8_t *r, int32_t v);
void __cdecl flight_set_b8(uint8_t *r, int32_t v);
void __cdecl flight_set_bank(uint8_t *r, int32_t v);
void __cdecl flight_set_state(uint8_t *r, int32_t v);
void __cdecl flight_set_f8(uint8_t *r, int32_t v);
void __cdecl flight_pick_bank(uint32_t unit);
int32_t __cdecl flight_circle_check(uint32_t unit, const int32_t *pt, float *radius);
void __cdecl flight_pick_turn(uint32_t unit);
void __cdecl flight_set_ac(uint8_t *r, int32_t v);
void __cdecl flight_set_e0(uint8_t *r, int32_t v);
long double __cdecl flight_turn_limit(const uint8_t *r);
void __cdecl flight_aim(uint32_t unit);
void __cdecl flight_tick(uint32_t unit);
void __cdecl flight_copy_108(uint8_t *r, const float *v);
void __cdecl flight_bank_left(uint8_t *r, float a);
void __cdecl flight_bank_right(uint8_t *r, float a);
void __cdecl flight_update_heading(uint32_t unit);
void __cdecl flight_approach(uint32_t unit);
int32_t __cdecl flight_facing_target(uint32_t unit, float angle);
void __cdecl flight_pick_pad(uint32_t unit);
void __cdecl flight_altitude_step(uint32_t unit);
void __cdecl flight_set_108(uint8_t *r, float x, float y);
void __cdecl flight_speed_step(uint32_t unit);
void __cdecl flight_take_off(uint32_t unit);
void __cdecl flight_set_c0(uint8_t *r, int32_t v);
void __cdecl flight_update_cell(uint8_t *u);
int32_t __cdecl map_point_inside(int32_t x, int32_t y);
void __cdecl flight_steer(uint8_t *r);
void __cdecl flight_turn_left(uint8_t *r, float a);
void __cdecl flight_turn_right(uint8_t *r, float a);

#endif
