/* Game logic: the two tests of a ring entry (ringtest.c) */
#ifndef DOMINION_ISO_RINGTEST_H
#define DOMINION_ISO_RINGTEST_H

#include <stdint.h>

int32_t __cdecl ring_point_free(int32_t x, int32_t y);
int32_t __cdecl ring_cell_taken(int32_t c);
int32_t __cdecl ring_cells(int32_t *at, int32_t n, int32_t *out, int32_t max);

#endif
