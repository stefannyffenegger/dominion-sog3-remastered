/* Game logic: the patrolling vehicles' cells (patrolveh.c) */
#ifndef DOMINION_ISO_PATROLVEH_H
#define DOMINION_ISO_PATROLVEH_H

void __cdecl vehicles_patrol_update(void);

int32_t __cdecl cell_off_or_taken(int32_t c);
void __cdecl vehicle_back_out(uint8_t *u);

#endif
