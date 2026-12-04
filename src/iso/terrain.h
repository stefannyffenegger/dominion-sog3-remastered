/* Game logic: the AI's terrain analysis, the parts every game runs (terrain.c) */
#ifndef DOMINION_ISO_TERRAIN_H
#define DOMINION_ISO_TERRAIN_H

#include <stdint.h>

void __cdecl ta_clear_table(void);
int32_t __cdecl aoa_free(void **aoa);
void __cdecl ta_free(void);
void __cdecl ta_init(void);
int32_t *__cdecl aoa_new(void);
uint32_t *__cdecl aoa_add_sector(int32_t *aoa, uint32_t sector);
int32_t *__cdecl kt_find(uint32_t sector, int32_t type);
int32_t *__cdecl kt_add(int32_t type, uint32_t sector, int32_t value);
int32_t __cdecl sdl_aoa(uint8_t *rec);
int32_t __cdecl sdl_kt(uint8_t *rec);
int32_t __cdecl corridor_end(uint32_t sector, uint32_t dir);
int32_t __cdecl corridor_length(uint32_t from, uint32_t to, uint32_t dir);
uint32_t __cdecl corridor_line(uint32_t sector, uint32_t dir);
int32_t *__cdecl corridor_aoa(uint32_t from, uint32_t to, int32_t n, uint32_t dir);
int32_t __cdecl find_corridors(void);
int32_t __cdecl aoas_touch(const int32_t *a, const int32_t *b);
int32_t *__cdecl aoas_merge(int32_t *a, int32_t *b);
int32_t __cdecl merge_once(void);
int32_t __cdecl merge_corridors(void);
void __cdecl aoa_close_end(int32_t *a, int32_t sector);
int32_t __cdecl aoas_cross(const int32_t *a, const int32_t *b);
int32_t __cdecl find_key_terrain(void);
uint32_t *__cdecl aoa_middle(const int32_t *a);
int32_t __cdecl find_secondary_terrain(void);
int32_t __cdecl sector_gap(uint32_t a, uint32_t b);
int32_t __cdecl open_end_gap(const int32_t *a, uint32_t sector);
int32_t __cdecl point_blocked(int32_t x, int32_t y);
uint32_t __cdecl sector_blocked(uint32_t sector);
int32_t __cdecl open_neighbour(uint32_t sector, uint32_t most);
int32_t __cdecl base_at(uint32_t sector);
int32_t __cdecl find_bases(void);
void __cdecl find_alternate_bases(void);
void __cdecl aoa_log_sectors(const int32_t *a);
void __cdecl aoa_log(const int32_t *a);
void __cdecl aoas_log(int32_t sectors);
void __cdecl kts_log(void);
void __stdcall ta_run(uint8_t *iso);
int32_t __stdcall kt_nearest(uint32_t from, int32_t type, int32_t(__cdecl *test)(uint32_t, int32_t));
void __cdecl sector_threats_log(void);
void __stdcall IsoPrintSectorThreatsC(uint8_t *iso);
int32_t __stdcall IsoGetTerrainTypeC(uint8_t *iso, int32_t sector);
#include "wintypes.h"
#include "platform.h"
int32_t __cdecl ta_write(PlatMmio f);

#endif
