/* Game logic: wall segments (walls.c) */
#ifndef DOMINION_ISO_WALLS_H
#define DOMINION_ISO_WALLS_H

#include <stdint.h>

int32_t __cdecl unit_is_post(int16_t unit);
uint32_t __cdecl wall_post_near(int32_t x, uint32_t y, int16_t *dir);
int16_t __cdecl wall_segment_alloc(void);
int16_t __cdecl wall_segment_build(uint32_t a, uint32_t b);
void __cdecl wall_crush_between(uint8_t *a, uint8_t *b);
int32_t __cdecl walls_connect(uint32_t a, uint32_t b, uint32_t unused, int check);

int16_t __cdecl wall_piece_alloc(void);
void __cdecl wall_cell_set(int32_t x, int32_t y);
void __cdecl wall_side_cell_set(int32_t x, int32_t y);
void __cdecl wall_sides_set(int32_t x, uint32_t y, int16_t dir);
int16_t __cdecl wall_piece_at(int32_t x, uint32_t y, uint16_t dir, uint32_t owner);

int32_t __cdecl walls_connect_new(uint32_t a, uint32_t b);
void __cdecl IsoHideBeaconDirections(uint8_t *iso);
void __cdecl wall_piece_frame(int16_t k);
void __cdecl wall_pieces_refresh(void);

void __stdcall IsoInitEnergyWalls(uint8_t *iso, uint32_t wall, uint32_t arrow, uint32_t diamond, uint32_t nop);

void __cdecl post_connect_all(uint32_t post, int check);
void __cdecl post_update_walls(uint32_t post);
void __cdecl post_new(uint32_t post);
void __cdecl post_find_walls(uint32_t post);
uint32_t __cdecl segment_find(int16_t a, int16_t b);
void __cdecl wall_cell_clear(int32_t x, int32_t y);
void __cdecl wall_piece_free(int16_t k);
void __cdecl wall_piece_remove(int16_t *e, uint16_t dir);
void __cdecl post_mark_sides(int16_t post);
void __cdecl route_split(uint32_t a, uint32_t b, int32_t remove);
void __cdecl post_removed(uint32_t post);
int32_t __cdecl wall_drop_unless_down(uint32_t a, uint32_t b);
int32_t __cdecl unit_is_tower(int16_t unit);
void __cdecl beacon_arrow_stop(int16_t dir, int32_t second);
uint32_t __cdecl unit_beside(int32_t x, uint32_t y, int16_t dir);
int32_t __cdecl beacon_directions(int32_t x, uint32_t y, uint16_t player);

void __cdecl wall_cell_mark(uint32_t id, int32_t x, uint32_t y);

uint32_t __cdecl cell_wall_owner(int32_t x, uint32_t y);
int32_t __cdecl wall_unlink(uint32_t a, uint32_t b);
int32_t __cdecl wall_linked(uint32_t a, uint32_t b);
void __cdecl post_drop(uint32_t id);
void __cdecl wall_owner_changed(uint32_t id);

void __cdecl beacon_arrow_show(int32_t x, int32_t y, int16_t dir, int32_t alt);
void __cdecl wall_segment_rebuild(uint32_t a, uint32_t b);
void __cdecl wall_segments_refresh(void);

void __cdecl walls_free_all(void);

#endif
