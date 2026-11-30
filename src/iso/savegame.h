/* Game logic: saved games (savegame.c) */
#ifndef DOMINION_ISO_SAVEGAME_H
#define DOMINION_ISO_SAVEGAME_H

#include <stdint.h>

int32_t __cdecl save_slot_valid(const char *name);
int32_t __cdecl save_create(const char *name);
int32_t __cdecl save_open(const char *name);
int32_t __cdecl save_close(void);
void *__cdecl save_buf_alloc(uint32_t size);
int32_t __cdecl save_buf_free(void);
int32_t __cdecl save_chunk_write(const int32_t *chunk);
int32_t __cdecl save_chunk_peek(int32_t *type);
int32_t __cdecl save_chunk_read(void);
int32_t __cdecl save_write_header(void);
int32_t __cdecl save_check_header(const uint8_t *chunk);
int32_t __cdecl save_write_walls(void);
int32_t __cdecl save_read_walls(const uint8_t *chunk);
int32_t __cdecl save_write_state(void);
void __cdecl save_state_log(void);
void __cdecl player_beaten_mark(uint32_t p);

int32_t __cdecl save_write_map_path(void);
int32_t __cdecl save_read_map_path(const uint8_t *chunk);
int32_t __cdecl save_write_sdl(void);
int32_t __cdecl save_read_sdl(const uint8_t *chunk);
int32_t __cdecl save_write_ai(void);
int32_t __cdecl save_read_ai(const uint8_t *chunk);

int32_t __cdecl save_write_sectors(void);
int32_t __cdecl save_read_sectors(const uint8_t *chunk);

int32_t __cdecl save_write_reserve(void);
int32_t __cdecl save_read_reserve(const uint8_t *chunk);
int32_t __cdecl save_write_vectors(void);
int32_t __cdecl save_read_vectors(const uint8_t *chunk);
int32_t __cdecl save_write_map(void);
int32_t __cdecl save_read_map(const uint8_t *chunk);

int32_t __cdecl save_write_timers(void);
int32_t __cdecl save_read_timers(const uint8_t *chunk);
int32_t __cdecl save_write_selection(void);
int32_t __cdecl save_read_selection(const uint8_t *chunk);

int32_t __cdecl save_write_fog(void);
int32_t __cdecl save_read_fog(const uint8_t *chunk);
int32_t __cdecl save_write_mask(void);
int32_t __cdecl save_read_mask(const uint8_t *chunk);

int32_t __cdecl save_write_commander(void);
int32_t __cdecl save_read_commander(const uint8_t *chunk);
int32_t __cdecl save_write_key_terrain(void);
int32_t __cdecl save_read_key_terrain(const uint8_t *chunk);

int32_t __cdecl save_write_aoa(void);
int32_t __cdecl save_read_aoa(const uint8_t *chunk);
int32_t __cdecl save_read_aoa_sector(const uint8_t *chunk);
int32_t __cdecl save_write_unit(int32_t id);
int32_t __cdecl save_write_apc_list(int32_t id);
int32_t __cdecl save_write_hover(int32_t id);
int32_t __cdecl save_write_units(void);

int32_t __cdecl save_read_apc_list(const uint8_t *chunk);
int32_t __cdecl save_read_hover(const uint8_t *chunk);

int32_t __cdecl save_read_unit(const uint8_t *chunk);

void __cdecl save_restore_wells(const uint8_t *saved);

void __cdecl save_fix_timers(void);
int32_t __cdecl save_read_state(const uint8_t *saved);

int32_t __cdecl save_game(const char *name, int32_t keep);
int32_t __cdecl save_load_chunks(void);
int32_t __cdecl IsoLoadSavedGameC(uint8_t *iso, uint32_t name, uint32_t file, int32_t flag);

int32_t __cdecl IsoSaveGameC(uint8_t *iso, uint32_t name);
void __cdecl IsoQuickSaveGameC(uint8_t *iso, int32_t autosave);
void __cdecl IsoCompleteQuickSaveC(uint8_t *iso);
uint32_t __cdecl IsoIsSaveGamePresentC(uint8_t *iso);

#endif
