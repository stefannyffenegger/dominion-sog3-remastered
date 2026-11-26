/* Multiplayer: a unit killed by a network message (netkill.c) */
#ifndef DOMINION_ISO_NETKILL_H
#define DOMINION_ISO_NETKILL_H

#include <stdint.h>

void __cdecl net_kill_unit(uint32_t id, uint32_t by, uint32_t unused, uint32_t flag);

#endif
