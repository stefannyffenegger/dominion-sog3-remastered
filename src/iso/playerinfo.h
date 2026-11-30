/* Game logic: player count lookups, unit health, IsoBlastText (playerinfo.c) */
#ifndef DOMINION_ISO_PLAYERINFO_H
#define DOMINION_ISO_PLAYERINFO_H

#include <stdint.h>

int32_t __cdecl player_count_1b9b(int32_t p);
int32_t __cdecl player_count_1b97(int32_t p);
int32_t __cdecl can_rebuild(int32_t player, int32_t kind, uint32_t side);
void __cdecl ai_unit_mark(uint32_t p, uint32_t unit);
uint32_t __cdecl player_unseen(int32_t p);
uint32_t __cdecl game_difficulty(void);
uint32_t __cdecl game_clock_17dd(void);
int32_t __cdecl unit_send_to_meeting(uint32_t id, int32_t a2, int32_t a3, int32_t a4);
int32_t __cdecl unit_go_to_meeting(uint32_t id, int32_t kt_first, int32_t spot);
void __cdecl unit_heal(uint8_t *u);
void __cdecl unit_set_flag_2a(uint8_t *u, uint8_t v);
int32_t __cdecl IsoBlastTextC(uint8_t *iso, uint32_t font, uint32_t dib, int32_t colours, uint32_t text, int x, int y);
uint32_t __cdecl unit_max_health(uint8_t *u, uint8_t level);
int32_t __cdecl unit_health_share(uint8_t *u, uint8_t level);
int32_t __cdecl unit_health_share_98(uint8_t *u, uint8_t level);
int32_t __cdecl tech_allows(uint8_t player, int32_t kind, int32_t check);

int32_t __cdecl unit_send_to_kt(uint32_t id, int32_t sector, int32_t dx, int32_t dy, int32_t k);

#endif
