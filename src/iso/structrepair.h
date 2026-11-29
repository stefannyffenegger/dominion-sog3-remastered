/* Game logic: setting up a repair, a bridge's first segment (structrepair.c) */
#ifndef DOMINION_ISO_STRUCTREPAIR_H
#define DOMINION_ISO_STRUCTREPAIR_H

#include <stdint.h>

void __cdecl repair_setup(uint32_t id);
uint16_t __cdecl bridge_first(uint16_t id);

#endif
