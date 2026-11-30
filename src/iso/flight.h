/* Game logic: an aircraft's flight record (flight.c) */
#ifndef DOMINION_ISO_FLIGHT_H
#define DOMINION_ISO_FLIGHT_H

#include <stdint.h>

uint8_t *__cdecl flight_alloc(uint32_t unit);
void __cdecl flight_reset(uint32_t unit);
void __cdecl flight_frame_from_type(uint32_t unit);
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
void __cdecl flight_turn_phase(uint8_t *r);
void __cdecl flight_arrive(uint32_t unit);
int32_t __cdecl flight_set_target(uint32_t unit, int32_t *pt, int32_t how, int32_t when);
int32_t __cdecl flight_carries(uint32_t unit);
void __cdecl flight_set_24(uint8_t *r, float x, float y);
void __cdecl flight_set_2c(uint8_t *r, float x, float y);
int32_t __cdecl flight_order(uint32_t unit, int32_t *pt, int32_t how, int32_t when);
void __cdecl flight_set_frame(uint32_t unit, int32_t frame);

int32_t __cdecl hover_pad_c4(uint32_t id);
void __cdecl hover_pad_free(uint32_t id);
void __cdecl flight_set_110(uint8_t *h, uint32_t a, uint32_t b);
void __cdecl flight_set_118(uint8_t *h, int32_t v);

long double __cdecl flight_asin_f(float x);
long double __cdecl flight_asin(float x);
void __cdecl flight_circle_pad(uint32_t unit);

int32_t __cdecl cargo_count(uint8_t *u);
void __cdecl flight_set_11c(uint8_t *r, uint32_t a, uint32_t b);
int32_t __cdecl flight_in_range(uint32_t unit, int16_t x, int16_t y);
void __cdecl flight_fire(uint32_t unit);
void __cdecl flight_attack_net(uint32_t unit);
void __cdecl flight_seek_target(uint32_t unit);
void __cdecl flight_cruise(uint32_t unit);
void __cdecl flight_release(uint32_t unit);

uint32_t __cdecl HOVER_GetHoverPadOffsetC(uint32_t type);

void __cdecl flight_turn_home(uint32_t unit);
void __cdecl flight_net_move(uint32_t unit, int32_t *pt);

long double __cdecl flight_turn_space(uint32_t unit, const int32_t *pt);
int32_t __cdecl home_point(uint32_t unit, int32_t *pt);

int32_t __cdecl aircraft_send(uint32_t unit, int32_t *a, int32_t *b, uint32_t when, int32_t force);
void __cdecl flight_unload(uint32_t unit, int32_t force);

#endif
