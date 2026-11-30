/* Game logic: the path table (pathtable.c) */
#ifndef DOMINION_ISO_PATHTABLE_H
#define DOMINION_ISO_PATHTABLE_H

#include <stdint.h>
#include <windows.h>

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

void __cdecl path_link_remove(int16_t x1, int16_t y1, int16_t x2, int16_t y2);
void __cdecl sector_remove_pair(int16_t x1, int16_t y1, int16_t x2, int16_t y2);

void __cdecl PATH_NextRegionC(uint8_t *iso);

uint32_t __cdecl sector_cell_near(int32_t x, uint32_t y);
void __cdecl sector_table_grow(void);

int32_t __cdecl path_error(const char *file, int32_t line, const char *msg, const char *title, UINT flags);
int32_t __cdecl path_mark_link(int32_t k, uint32_t on);
int32_t __cdecl path_mark_link_on(int32_t k);
int32_t __cdecl path_mark_link_off(int32_t k);
int32_t __cdecl path_mark_all(void);
void __cdecl path_nodes_free(int16_t n);
int16_t __cdecl path_nodes_length(uint32_t from, int16_t n);
int16_t __cdecl path_link_way(int16_t a, int16_t b);
int16_t *__cdecl path_link_slot(int16_t a, int16_t b);
int32_t __cdecl path_link_all(void);
int32_t __cdecl region_cell_valid(int32_t x, int32_t y);
uint8_t __cdecl region_cell_get(int32_t x, int32_t y);
void __cdecl region_cell_set(int32_t x, int32_t y, uint8_t v);
void __cdecl region_note_link(int32_t r, uint8_t v);
int32_t *__cdecl fill_push(int32_t *sp, int32_t x, int32_t y);
int32_t *__cdecl fill_pop(int32_t *sp, int32_t *x, int32_t *y);
int32_t __cdecl region_fill(int32_t x, int32_t y, int32_t r);
int32_t __cdecl path_link_ends(void);
int32_t __cdecl path_link_cells(uint8_t *e);
int32_t __cdecl path_links_cells(void);
int32_t __cdecl path_regions(void);
int32_t __cdecl choke_prepare(void);

#endif
