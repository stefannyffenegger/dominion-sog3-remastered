/* Game logic: a refinery under a point, a group's middle (pickat.c) */
#ifndef DOMINION_ISO_PICKAT_H
#define DOMINION_ISO_PICKAT_H

#include <stdint.h>

uint16_t __cdecl refinery_at(int32_t x, int32_t y, uint32_t player, int32_t pad_only);
int32_t __cdecl group_middle(int32_t *x, int32_t *y, int32_t group, int32_t no_aircraft);

#endif
