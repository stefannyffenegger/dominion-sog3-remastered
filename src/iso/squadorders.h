/* Game logic: a computer player's squad orders (squadorders.c) */
#ifndef DOMINION_ISO_SQUADORDERS_H
#define DOMINION_ISO_SQUADORDERS_H

#include <stdint.h>

int32_t __cdecl squad_attack_target(int32_t s, int32_t t);
int32_t __cdecl squad_attack_on(int32_t s, int32_t t);
int32_t __cdecl squad_go_to_target(int32_t s, int32_t t);
int32_t __cdecl squad_retreat(int32_t s);
int32_t __cdecl squad_set_target(int32_t s, int32_t t);
uint32_t __cdecl squad_take_kind(int32_t kind, int32_t from, int32_t into, uint32_t n);
int32_t __cdecl squad_arrived(int32_t s, uint32_t prio);

#endif
