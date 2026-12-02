/* Game logic: the game window's message handler and the drag box (wndproc.c) */
#ifndef DOMINION_ISO_WNDPROC_H
#define DOMINION_ISO_WNDPROC_H

#include "platform.h"
#include <stdint.h>
#include <windows.h>

void __stdcall drag_box_draw(HDC dc);
int __stdcall drag_start(intptr_t pos);
int __stdcall drag_end(int cancel);
int __stdcall drag_move(intptr_t pos);
intptr_t PLAT_CALL iso_window_proc(PlatWindow wnd, uint32_t msg, uintptr_t wp, intptr_t lp);

#endif
