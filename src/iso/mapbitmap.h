/* Game logic: the map saved as a bitmap (mapbitmap.c) */
#ifndef DOMINION_ISO_MAPBITMAP_H
#define DOMINION_ISO_MAPBITMAP_H

#include <stdint.h>
#include <windows.h>

int32_t __cdecl bitmap_save(HBITMAP bm, HDC dc);
void __cdecl IsoMap2BitmapC(uint8_t *iso);

#endif
