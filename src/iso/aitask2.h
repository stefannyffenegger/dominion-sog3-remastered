/* Game logic: the AI's attack and implant virus tasks (aitask2.c) */
#ifndef DOMINION_ISO_AITASK2_H
#define DOMINION_ISO_AITASK2_H

#include <stdint.h>

int32_t __cdecl task_new_attack(int32_t player, int32_t threat, int32_t kind, int32_t steps);
int32_t __cdecl task_attack(int32_t t);
int32_t __cdecl task_new_virus(int32_t player, int32_t kind, int32_t steps);
int32_t __cdecl task_virus(int32_t t);

#endif
