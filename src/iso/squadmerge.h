/* Game logic: moving units between squads, merging and releasing squads (squadmerge.c) */
#ifndef DOMINION_ISO_SQUADMERGE_H
#define DOMINION_ISO_SQUADMERGE_H

#include <stdint.h>

int32_t __cdecl squad_take(int32_t t, int32_t s);
int32_t __cdecl squad_merge(int32_t into, int32_t from, int32_t release);
int32_t __cdecl squad_idle(int32_t s);
int32_t __cdecl squad_fill(int32_t from, int32_t s, uint32_t strength, uint32_t health);
int32_t __cdecl squad_ready(int32_t s);

#endif
