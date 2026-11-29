/* Game logic: unit type lookups, rank names (unitinfo.c) */
#ifndef DOMINION_ISO_UNITINFO_H
#define DOMINION_ISO_UNITINFO_H

#include <stdint.h>

int32_t __cdecl kind_cost_materials(uint32_t k);
int32_t __cdecl kind_cost_men(uint32_t k);
int32_t __cdecl unit_type(uint32_t unit);
int32_t __cdecl unit_is_wall_piece(uint32_t unit);
int32_t __cdecl can_build(int32_t player, int32_t kind, uint32_t side, int32_t check);
int32_t __cdecl unit_is_structure(uint32_t unit);
int32_t __cdecl unit_repair_blocked(uint32_t unit);
int32_t __cdecl unit_type_value0(uint32_t unit);
int32_t __cdecl unit_type_field(uint32_t unit, uint8_t which);
int32_t __cdecl unit_kind_quarter(uint32_t unit);
char *__cdecl unit_type_name(int32_t k, char *out);
char *__cdecl ai_task_type_name(uint32_t v, char *out);
char *__cdecl ai_task_state_name(uint32_t v, char *out);
char *__cdecl ai_attitude_name(uint32_t v, char *out);
char *__cdecl ai_squad_kind_name(uint32_t v, char *out);
uint32_t __cdecl unit_valid_target(uint32_t unit);
int32_t __cdecl unit_being_built(uint32_t unit);
int32_t __cdecl unit_takes_orders_from(uint32_t unit, uint8_t p);
void __cdecl unit_set_1b1(uint32_t unit, uint16_t v);
void __cdecl start_build(int32_t player, int32_t kind, int32_t side);
void __cdecl cancel_build(int32_t player, int32_t kind, int32_t side);
uint32_t __cdecl unit_place_new(uint32_t player, uint32_t kind, uint32_t a3, int32_t a4, uint32_t a5, uint32_t a6,
                                int32_t flag);
void __cdecl ai_unit_attack(uint32_t id, uint32_t target);
void __cdecl unit_stop(uint32_t unit);
void __cdecl ai_unit_infect(uint32_t id, uint32_t target);
void __cdecl unit_move_ai(uint32_t unit, int32_t x, int32_t y, int32_t n, int32_t k);
void __cdecl unit_action_on_off(uint32_t id, int32_t on);
uint32_t __stdcall IsoSellUnit(uint8_t *iso, uint32_t id);

#endif
