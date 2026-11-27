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

#endif
