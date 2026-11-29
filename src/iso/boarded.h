/* Game logic: a structure losing its virus, getting into and out of a carrier (boarded.c) */
#ifndef DOMINION_ISO_BOARDED_H
#define DOMINION_ISO_BOARDED_H

#include <stdint.h>

void __cdecl virus_remove(uint32_t id, int32_t announce);
void __cdecl unit_boarded(uint32_t id, uint32_t carrier);
void __cdecl unit_got_out(uint32_t id);

#endif
