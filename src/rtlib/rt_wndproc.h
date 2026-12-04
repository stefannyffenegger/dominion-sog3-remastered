/* Engine core: the engine window's procedure (rt_wndproc.c) */
#ifndef DOMINION_RTLIB_RT_WNDPROC_H
#define DOMINION_RTLIB_RT_WNDPROC_H

#include "platform.h"
#include <stdint.h>
#include "wintypes.h"

typedef uint32_t U;
void __stdcall paint_black(PlatWindow w);
void __stdcall window_activate(PlatWindow hwnd, U active_arg, U unused);
U __stdcall window_class_register(U skip);
void __cdecl idle_rearm(void);
void __cdecl window_stopped(void);
void __cdecl window_close(void);
void __cdecl deferred_run(void);
void __cdecl window_paint(void);
void __stdcall window_alt_key(PlatWindow hwnd, uintptr_t wp, intptr_t lp);
intptr_t PLAT_CALL window_proc(PlatWindow hwnd, uint32_t msg, uintptr_t wp, intptr_t lp);

#endif
