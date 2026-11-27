/* Game logic: the sell, repair and upgrade commands on a structure (structcmd.c) */
#ifndef DOMINION_ISO_STRUCTCMD_H
#define DOMINION_ISO_STRUCTCMD_H

#include <stdint.h>

int __cdecl struct_sell(uint32_t id);
void __cdecl struct_set_repair(uint32_t id, uint32_t on, uint32_t automatic);
void __cdecl struct_repair(uint32_t id, int32_t quiet);
int __cdecl struct_upgrade(uint32_t id);

#endif
