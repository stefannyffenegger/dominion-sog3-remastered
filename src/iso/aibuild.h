/* Game logic: the AI's building tasks (aibuild.c) */
#ifndef DOMINION_ISO_AIBUILD_H
#define DOMINION_ISO_AIBUILD_H

#include <stdint.h>

int32_t __cdecl ai_request_unit(int32_t player, int32_t type, int32_t kind, uint32_t prio, int32_t by, int32_t again,
                                int32_t steps);
int32_t __cdecl task_type_done(int32_t player, int32_t kind, int32_t keep);
int32_t __cdecl task_release(int32_t player, int32_t by);
int32_t __cdecl ai_build_turn(int32_t player);
int32_t __cdecl build_task_try(int32_t t);
int32_t __cdecl build_task_done(int32_t t);
void __cdecl ai_set_wanted(int32_t player, int32_t materials, int32_t men);
void __cdecl ai_build_done(int32_t player);
int32_t __cdecl ai_can_afford(int32_t player);

int32_t __cdecl build_spot_ok(uint32_t player, int32_t kind, int32_t side, int32_t x, uint32_t y);
int32_t __cdecl unit_x(uint16_t id);
int32_t __cdecl unit_y(uint16_t id);
uint8_t *__cdecl ring_entry(int32_t r);
int32_t __cdecl build_spot_offset(uint8_t player, uint8_t side, int32_t x, int32_t y, uint32_t kind, uint16_t target,
                                  int16_t *out, double scale);
int32_t __cdecl build_site_find(int32_t squad, uint16_t kind, int16_t *out);

void __cdecl build_place(uint32_t player, int32_t kind, int32_t side, int32_t x, uint32_t y, int32_t check);
int32_t __cdecl build_site_choose(int32_t t, uint32_t kind);
void __cdecl build_place_step(int32_t t, uint32_t kind);
void __cdecl building_place_start(uint32_t player, int32_t kind);

#endif
