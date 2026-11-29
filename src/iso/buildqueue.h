/* Game logic: the build slots, the counters' setup (buildqueue.c) */
#ifndef DOMINION_ISO_BUILDQUEUE_H
#define DOMINION_ISO_BUILDQUEUE_H

#include <stdint.h>

void __cdecl build_slot_cancel(uint8_t player, int32_t kind);
void __stdcall IsoUpdateMMStringC(uint8_t *iso);
void __stdcall IsoSetMenMatC(uint8_t *iso, int32_t player, int32_t men, int32_t mat);
void __stdcall IsoInitBuildStartC(uint8_t *iso, int32_t player, uint32_t kind, int32_t script, int32_t a5,
                                  int32_t a6, int32_t arg1, int32_t arg2, int32_t cost0, int32_t cost1, int32_t time);
int32_t __cdecl upgrade_base(int32_t *kind, uint8_t *level, uint8_t player);
int32_t __cdecl build_script_run(uint8_t slot, uint8_t how, uint8_t player);
void __stdcall IsoInitMenMatStringsC(uint8_t *iso, uint32_t men_var, uint32_t mat_var, uint32_t men_sprite,
                                     uint32_t men_pos, uint32_t mat_sprite, uint32_t mat_pos, uint32_t font,
                                     uint32_t c34a, uint32_t c346, uint32_t c342);

#endif
