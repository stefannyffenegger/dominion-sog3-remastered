/* Game logic: a soldier in its resting pose getting health back (unitheal.c) */
#ifndef DOMINION_ISO_UNITHEAL_H
#define DOMINION_ISO_UNITHEAL_H

#include <stdint.h>

void __cdecl unit_rest_heal(uint8_t *u);
void __cdecl unit_halt(uint32_t id);

#endif
