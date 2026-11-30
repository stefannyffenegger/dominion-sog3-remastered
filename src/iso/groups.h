/* Game logic: the players' numbered groups (groups.c) */
#ifndef DOMINION_ISO_GROUPS_H
#define DOMINION_ISO_GROUPS_H

#include <stdint.h>

int32_t __cdecl records_1017c888_alloc(int32_t n);
uint32_t __cdecl unit_group_entry(int32_t unit);
void __cdecl unit_groups_drop(int32_t unit);
int32_t __cdecl unit_group_slot(int32_t unit);
void __cdecl group_attack(uint8_t *u, uint32_t target);
uint32_t __cdecl group_leader(uint32_t g);
void __cdecl group_set_leader(uint32_t g, uint32_t unit);
void __cdecl group_clear_leader(uint32_t g);
uint32_t __cdecl group_new_leader(uint32_t g, uint32_t old);
void __cdecl group_follow(uint32_t leader);
int32_t __cdecl unit_send_back(uint32_t id, int32_t fallback);

int32_t __cdecl groups_read(void *f);
int32_t __cdecl groups_write(void *f);
void __cdecl groups_free(void);

void __cdecl commander_thumper_toggle(uint32_t id);
int32_t __stdcall IsoToggleCommanderThumperC(uint8_t *iso, uint32_t player);

#endif
