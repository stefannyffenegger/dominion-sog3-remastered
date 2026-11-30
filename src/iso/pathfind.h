/* Game logic: the path finder (pathfind.c) */
#ifndef DOMINION_ISO_PATHFIND_H
#define DOMINION_ISO_PATHFIND_H

#include <stdint.h>

int32_t __cdecl path_find(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int16_t *head, int32_t a6, uint32_t unit,
                          int32_t a8);
int32_t __cdecl pf_goal_near(int32_t *start, int32_t *goal);

int32_t __cdecl pathfind_free(void);

int32_t __cdecl cells_close(int32_t x1, int32_t y1, int32_t x2, int32_t y2);

int32_t __cdecl band_blocked(int32_t cell, int32_t col, int32_t row);
int32_t __cdecl path_find_band(int32_t x0, uint32_t y0, int32_t x1, uint32_t y1, int16_t *head);

#endif
