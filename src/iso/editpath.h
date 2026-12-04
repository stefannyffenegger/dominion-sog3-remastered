/* Game logic: the map editor's path key segments (editpath.c) */
#ifndef DOMINION_ISO_EDITPATH_H
#define DOMINION_ISO_EDITPATH_H

#include <stdint.h>
#include "wintypes.h"

int32_t __cdecl keyseg_add(int16_t x1, int16_t y1, int16_t x2, int16_t y2);
int32_t __cdecl keyseg_set(int16_t k, int16_t x1, int16_t y1, int16_t x2, int16_t y2);
long double __cdecl point_line_distance(const int32_t *a, const int32_t *b, const int32_t *p);
int32_t __cdecl editpath_picked(void);
void __cdecl editpath_add(int16_t x, int16_t y);
void __cdecl editpath_drag(int16_t x, int16_t y);
int32_t __cdecl keyseg_delete(int32_t k);
int32_t __cdecl keyseg_hit(const int32_t *a, const int32_t *b, const int32_t *p);
int32_t __cdecl editpath_pick(const POINT *pt, int32_t add);
void __cdecl editpath_drop(int16_t x, int16_t y);
int32_t __cdecl keyseg_clip(int32_t *a, int32_t *b, const int32_t *r);
void __cdecl draw_line8(uint8_t *bits, int16_t pitch, const int32_t *a, const int32_t *b, uint8_t c);
void __cdecl editpath_redraw(void);
int32_t __cdecl EDITPATH_DeleteAllSelectedKeySegmentsC(uint8_t *iso);
void __cdecl EDITPATH_BeginEditModeC(uint8_t *iso);
void __cdecl EDITPATH_DrawKeyPointSegmentsOnRadarC(void);

#endif
