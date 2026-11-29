/* Game logic: writing a scenario's description file (sdlsave.c) */
#ifndef DOMINION_ISO_SDLSAVE_H
#define DOMINION_ISO_SDLSAVE_H

#include <stdint.h>

int32_t __cdecl sdl_save(const char *map, int32_t is_wxm, int32_t players, const int32_t *races);
int32_t __cdecl unit_save_order(const int16_t *a, const int16_t *b);

#endif
