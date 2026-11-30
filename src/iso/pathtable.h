/* Game logic: the path table (pathtable.c) */
#ifndef DOMINION_ISO_PATHTABLE_H
#define DOMINION_ISO_PATHTABLE_H

#include <stdint.h>

void __cdecl path_table_fill(uint8_t *cells);
int32_t __cdecl path_table_init(void);
int32_t __cdecl point_on_map(int32_t x, int32_t y);
uint32_t __cdecl path_cell_at(int32_t x, uint32_t y);
uint8_t *__cdecl path_area(int32_t n);
uint8_t *__cdecl path_sector(int32_t n);
int32_t __cdecl path_sector_count(void);
void __cdecl path_slots_walk(void *path);
int32_t __cdecl sector_corridor_clear(uint8_t *s);
void __cdecl sector_check(uint8_t *s);
int32_t __cdecl sector_add(int32_t x1, int32_t y1, int32_t x2, int32_t y2);
void __cdecl sector_link(int32_t a, int32_t b);
void __cdecl sector_add_pair(int32_t x1, int32_t y1, int32_t x2, int32_t y2);
int32_t __cdecl sector_edge_find(int32_t cell, uint8_t *s);
int32_t __cdecl sector_edge_nearest(int32_t cell, uint8_t *s);
void __cdecl path_sectors_draw(void);

void *__cdecl path_buffer_alloc(void);
void __cdecl path_buffer_free(void);
void __cdecl EDITPATH_EndEditModeC(void);
void __cdecl path_table_free(void);

#endif
