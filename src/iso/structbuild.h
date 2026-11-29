/* Game logic: a structure being built up (structbuild.c) */
#ifndef DOMINION_ISO_STRUCTBUILD_H
#define DOMINION_ISO_STRUCTBUILD_H

#include <stdint.h>

int32_t __cdecl structure_build_start(uint32_t id);
void __cdecl structure_build_step(uint32_t id);

#endif
