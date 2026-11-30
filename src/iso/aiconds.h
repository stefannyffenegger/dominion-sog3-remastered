/* Game logic: AI script condition helpers (aiconds.c) */
#ifndef DOMINION_ISO_AICONDS_H
#define DOMINION_ISO_AICONDS_H

#include <stdint.h>

int32_t __cdecl ai_compare(int32_t a, int32_t b, uint32_t op);
int32_t __cdecl ai_condition_value(int32_t player, uint8_t *c, uint32_t a, uint32_t b, uint32_t d, uint32_t e);
void __cdecl ai_condition_update(int32_t player, uint8_t *c);
int32_t __cdecl ai_condition_true(void);
int32_t __cdecl ai_squad_attacked(int32_t player, int32_t kind);
int32_t __cdecl ai_condition_difficulty(int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_unseen(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_clock(int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_materials(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_units(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_units_value(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_others(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_all(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_kind(int32_t self, int32_t player, int32_t kind, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_home_units(int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_home_kind(int32_t player, int32_t kind, uint32_t op, int32_t value);

int32_t __cdecl ai_condition_false(void);
int32_t __cdecl ai_condition_false2(void);
int32_t __cdecl ai_squad_flag_e0(int32_t player, int32_t kind);
int32_t __cdecl ai_squad_flag_e4(int32_t player, int32_t kind);
int32_t __cdecl ai_squad_flag_e8(int32_t player, int32_t kind);
int32_t __cdecl ai_squad_flag_ec(int32_t player, int32_t kind);
uint32_t __cdecl event_player_bit(int32_t event, uint8_t player);
int32_t __cdecl ai_condition_event(int32_t self, uint8_t player, int32_t event);
int32_t __cdecl ai_condition_6a(int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_squads(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_men(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_transports(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_count_aa(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_count_a6a8(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_count_7a(int32_t self, int32_t player, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_count_n(int32_t self, int32_t player, int32_t n, uint32_t op, int32_t value);
int32_t __cdecl ai_condition_home_11c(int32_t player, uint32_t op, int32_t value);

#endif
