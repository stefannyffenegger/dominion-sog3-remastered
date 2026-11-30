/* Game logic: the AI's task handlers (aihandlers.c) */
#ifndef DOMINION_ISO_AIHANDLERS_H
#define DOMINION_ISO_AIHANDLERS_H

#include <stdint.h>

int32_t __cdecl task_new_upgrade(int32_t player, int32_t target, int32_t a, int32_t steps);
int32_t __cdecl task_upgrade(int32_t t);
int32_t __cdecl squads_new_defend(int32_t player, int32_t steps);
int32_t __cdecl task_new_defend(int32_t player, int32_t squad, int32_t steps);
void __cdecl defend_lost(int32_t t, int32_t squad, int32_t a3);
void __cdecl defend_engage(int32_t t, int32_t squad, int32_t target);
void __cdecl defend_cleared(int32_t t, int32_t squad, int32_t a3);
int32_t __cdecl task_defend(int32_t t);
int32_t __cdecl task_new_rush(int32_t player, int32_t type, int32_t steps);
int32_t __cdecl task_rush(int32_t t);
int32_t __cdecl task_new_strike(int32_t player, int32_t steps);
int32_t __cdecl task_strike(int32_t t);
void __cdecl unit_ai_sell(uint16_t id);
int32_t __cdecl unit_is_economy(uint16_t id);
int32_t __cdecl task_new_sell(int32_t player, int32_t squad, int32_t mode, int32_t steps);
int32_t __cdecl task_sell(int32_t t);
uint32_t __cdecl unit_has_virus(uint16_t id);
void __cdecl unit_send_cure(uint32_t id, uint32_t target);
int32_t __cdecl task_new_cure(int32_t player, int32_t steps);
int32_t __cdecl task_cure(int32_t t);
int32_t __cdecl task_new_suppress(int32_t player, int32_t parent, int32_t steps);
int32_t __cdecl task_suppress(int32_t t);
int32_t __cdecl task_new_transport(int32_t player, int32_t type, int32_t steps);
int32_t __cdecl task_transport(int32_t t);

uint16_t __cdecl unit_target_of(uint16_t id);
int32_t __cdecl squad_move_to(int32_t s, int32_t x, uint32_t y);
void __cdecl squad_return_to_base(int32_t s, int32_t squad, uint32_t n);
int32_t __cdecl base_call_help(int32_t base, int32_t squad, int32_t threat);

int32_t __cdecl squad_repair_mode(int32_t s, int32_t mode);

int32_t __cdecl base_squad_pick(int32_t player);
int32_t __cdecl structure_lost(uint32_t id, int32_t player);

void __cdecl ai_upgrade_unit(uint32_t id);

#endif
