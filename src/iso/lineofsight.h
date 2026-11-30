/* Game logic: clear lines between units (lineofsight.c) */
#ifndef DOMINION_ISO_LINEOFSIGHT_H
#define DOMINION_ISO_LINEOFSIGHT_H

#include <stdint.h>

void __cdecl line_visit(int32_t x, int32_t y);
int32_t __cdecl unit_is_wall(int16_t unit);
int32_t __cdecl map_cell_valid(int32_t x, int32_t y);
int32_t __cdecl unit_route_kind1(int16_t unit, int16_t dir);
int32_t __cdecl unit_route_kind2(int16_t unit, int16_t dir);
int32_t __cdecl line_side_blocked(int32_t x, uint32_t y, int16_t dir);
int32_t __cdecl line_squeezed(int32_t x1, uint32_t y1, int32_t x2, uint32_t y2, int16_t dir);
int32_t __cdecl unit_fire_line_clear(uint32_t unit, uint32_t target);
uint32_t __cdecl units_on_line(uint32_t a, uint32_t b, int32_t *ids);
int32_t __cdecl pieces_grow(int32_t from);
void __cdecl cell_unmark(int32_t x, int32_t y);
void __cdecl cells_unmark_beside(int32_t x, uint32_t y, int16_t dir);
uint32_t __cdecl route_neighbour(int16_t unit, int16_t dir);

int32_t __cdecl is_structure(int16_t unit);
int32_t __cdecl wall_pair_linked(int16_t a, int16_t b);
uint16_t __cdecl wall_post_along(int32_t x, uint32_t y, int16_t dir);

#endif
