/* Game logic: the main loop (mainloop.c) */
#ifndef DOMINION_ISO_MAINLOOP_H
#define DOMINION_ISO_MAINLOOP_H

#include <stdint.h>

void __stdcall main_loop(uint8_t *iso);
uint32_t __cdecl game_clock(void);
void __cdecl net_lag_out(void);

#endif
