/* Game logic: the group move (groupmove.c) */
#ifndef DOMINION_ISO_GROUPMOVE_H
#define DOMINION_ISO_GROUPMOVE_H

#include <stdint.h>

void __cdecl group_move(int32_t player, int32_t x, uint32_t y, uint32_t a4, uint32_t action, int32_t no_leader,
                        uint32_t a7);

int32_t __cdecl scatter_can_move(uint8_t *u);
void __cdecl clamp_to_map(int32_t *x, int32_t *y);
int32_t __cdecl scatter_way_free(int32_t x, int32_t y, const float *dir);
void __cdecl scatter_group(int32_t player);

#endif
