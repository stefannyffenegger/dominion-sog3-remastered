/* Game logic: what some weapon effects do when they hit or end (effecthit.c) */
#ifndef DOMINION_ISO_EFFECTHIT_H
#define DOMINION_ISO_EFFECTHIT_H

#include <stdint.h>

void __cdecl effect_place_end(uint32_t id);
void __cdecl effect_emp_end(uint32_t id);
void __cdecl effect_capture_end(uint32_t id);
void __cdecl unit_emp_hit(uint32_t id);
void __cdecl unit_emp_recover(uint32_t id);
int32_t __cdecl effect_convert_tick(uint32_t id);
void __cdecl unit_convert(uint32_t by, uint32_t id, int16_t player, int16_t weapon);
void __cdecl effect_end_plain(uint32_t id);

#endif
