/* Game logic: a unit coming out of its plant (plantexit.c) */
#ifndef DOMINION_ISO_PLANTEXIT_H
#define DOMINION_ISO_PLANTEXIT_H

#include <stdint.h>

int32_t __cdecl plant_exit_point(uint32_t plant, int32_t *x, int32_t *y, int32_t *dir, int tries, int turn, int unused,
                                 int pads);
int32_t __cdecl unit_leave_plant(uint32_t id);
int32_t __cdecl unit_exit_plant(uint32_t id);

#endif
