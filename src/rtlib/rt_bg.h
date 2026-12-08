/* Engine core: backgrounds, palette commands, growable arrays, screen capture and
 * background transitions (rt_bg.c) */
#ifndef DOMINION_RTLIB_RT_BG_H
#define DOMINION_RTLIB_RT_BG_H

#include <stdint.h>
#include "wintypes.h"
#include "ptr32.h"

typedef struct RtArray {
    PTR32_T(uint8_t *) data; /* (PTR32_GET(uint8_t *, a->data)) */
    uint32_t count, capacity, elem, grow;
} RtArray;
_Static_assert(sizeof(RtArray) == 0x14, "RtArray");

void __stdcall bg_cmd(uint8_t *c);
void __stdcall bg_set(uint8_t *c);
void __cdecl bg_clear(void);
void __stdcall bg_load(uint8_t *p);
void __stdcall bg_size(uint8_t *bm);
uint8_t *__stdcall bg_bitmap(uint32_t id);
void __stdcall bg_repaint(RECT *r);
void __stdcall bg_apply(RECT *out);
void __stdcall bg_color(uint32_t color);
void __stdcall bg_fill(uint32_t color);
void __stdcall bg_tiles(uint32_t map, int repaint);
int __stdcall bg_transition(uint8_t *c);
void __stdcall palette_cmd(uint8_t *c);
void __stdcall palette_load_cmd(uint8_t *c);
void __cdecl RtGetScrollBox(uint8_t *rt, int32_t *r);
uint32_t __cdecl RtGetBackground(uint8_t *rt);
void __cdecl RtSetBackground(uint8_t *rt, uint32_t bm, int repaint);
void __cdecl RtSetComposeBackground(uint8_t *rt, int repaint);
void __cdecl RtSetScrollBox(uint8_t *rt, const int32_t *r);
void __cdecl RtSetTileBackground(uint8_t *rt, uint32_t map, int repaint);

void *__stdcall array_add(RtArray *a);
uint32_t __stdcall array_remove(RtArray *a, uint32_t i);
void __stdcall array_free(RtArray *a);
void *__stdcall array_at(RtArray *a, uint32_t i);
int __stdcall array_init(RtArray *a, uint32_t elem, uint32_t n, uint32_t grow);

void __cdecl rt_error(int code, ...);
void __cdecl rt_debug_str(LPCSTR s);

int __stdcall dib_save_bmp(uint8_t *bm, LPSTR path);

void __stdcall bg_effect(uint32_t dst, uint32_t src, const uint32_t *params);
void __stdcall fx_blinds(uint32_t n);
void __stdcall fx_close(uint32_t steps, int sides);
void __stdcall fx_open(int steps, int sides);
void __stdcall fx_show(const int32_t *r);
void __stdcall fx_sides(const int32_t *a, const int32_t *b);
void __stdcall fx_bands(const int32_t *a, const int32_t *b);
void __stdcall fx_rect(int step, int32_t *r, int steps, int sides);
void __stdcall fx_roll(uint32_t n, uint32_t ms);
void __stdcall fx_slide_x(uint32_t n, uint32_t ms, int dir);
void __stdcall fx_slide_y(uint32_t n, uint32_t ms, int dir);

#endif
