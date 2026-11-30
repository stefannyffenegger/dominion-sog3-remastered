/* Game logic: setting up a repair, a bridge's first segment (structrepair.c) */
#ifndef DOMINION_ISO_STRUCTREPAIR_H
#define DOMINION_ISO_STRUCTREPAIR_H

#include <stdint.h>

void __cdecl repair_setup(uint32_t id);
uint16_t __cdecl bridge_first(uint16_t id);

int32_t __cdecl bridge_any_repairing(uint32_t id);
void __cdecl bridge_repair_toggle(uint32_t id, int32_t on);
void __cdecl ai_repair_stop(uint32_t id);
void __cdecl ai_repair_start(uint32_t id);

void __cdecl unit_auto_repair_anim(uint32_t id, uint32_t on);

#endif
