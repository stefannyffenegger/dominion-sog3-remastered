/* The game logic, 0x100eacd0-0x100eb405: the map editor's "capture map", which drew the whole
 * map screen by screen, copied it from the screen with GDI and saved it as DomMap<n>.BMP.
 * Dropped in step 3b (Dominion's game never calls it; see docs/HIDDEN_AND_UNUSED.md). */
#include "iso_core.h"
#include "mapbitmap.h"

/* 0x100eacd0 (exported): does nothing */
void __cdecl IsoMap2BitmapC(uint8_t *iso)
{
    g_iso_SET(iso);
}
