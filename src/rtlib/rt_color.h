/* Engine core: palette entries for colors a script asks for (rt_color.c) */
#ifndef DOMINION_RTLIB_RT_COLOR_H
#define DOMINION_RTLIB_RT_COLOR_H

#include <stdint.h>

typedef uint32_t U;
int __stdcall color_find(U rgb);
int __stdcall color_add(U entry);
U __stdcall color_nearest(U rgb);
U __stdcall color_index(U rgb);

#endif
