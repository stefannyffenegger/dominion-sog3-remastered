/* Game logic: carrying out scenario description records (sdlexec.c) */
#ifndef DOMINION_ISO_SDLEXEC_H
#define DOMINION_ISO_SDLEXEC_H

#include <stdint.h>

int32_t __stdcall unit_by_place(uint8_t *iso, int32_t x, int32_t y);
int __cdecl sdl_exec(uint32_t i);

#endif
