/* Game logic: the patrolling soldiers (patrolsoldier.c) */
#ifndef DOMINION_ISO_PATROLSOLDIER_H
#define DOMINION_ISO_PATROLSOLDIER_H

void __cdecl soldiers_patrol_update(void);
int32_t __cdecl soldier_unstick(uint8_t *u, int32_t how);

int32_t __cdecl way_entry_compare(const void *a, const void *b);

#endif
