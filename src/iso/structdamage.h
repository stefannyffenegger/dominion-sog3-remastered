/* Game logic: a structure blowing up, and its damage look (structdamage.c) */
#ifndef DOMINION_ISO_STRUCTDAMAGE_H
#define DOMINION_ISO_STRUCTDAMAGE_H

#include <stdint.h>

int32_t __cdecl structure_blow_up(uint16_t id);
void __cdecl structure_damaged(uint32_t id);

#endif
