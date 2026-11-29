/* Game logic: small unit tests, a unit stopping (unitrel.c) */
#ifndef DOMINION_ISO_UNITREL_H
#define DOMINION_ISO_UNITREL_H

#include <stdint.h>

int32_t __cdecl players_allied(uint32_t a, uint32_t b);
int32_t __cdecl unit_rec_is_post(const uint8_t *u);
int32_t __cdecl id_is_post(int16_t id);
int32_t __cdecl ignores_marks(const uint8_t *u);
int32_t __cdecl unit_is_bridge(const uint8_t *u);
int32_t __cdecl id_is_bridge(int16_t id);
void __cdecl unit_idle(uint8_t *u);

#endif
