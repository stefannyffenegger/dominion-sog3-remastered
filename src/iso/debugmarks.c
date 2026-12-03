/* The game logic: the debug view's crosses on the map (up to 128, 12 bytes each at
 * 0x101806e8: x, y, white), 0x100d5e5c and 0x100d6003. Drawing them (0x100d601d, GDI) was
 * dropped in step 3b. */
#include "iso_core.h"
#include "debugmarks.h"

#define COUNT G(int32_t, 0x10159240)
#define MARKS ((int32_t *)ORIG_PTR(0x101806e8))

/* 0x100d5e5c: adds a cross at (x, y) unless one is already there; the number of crosses */
int32_t __cdecl debug_mark(int32_t x, int32_t y, int32_t white)
{
    if (COUNT < 0x80) {
        int32_t found = -1;
        for (int32_t i = 0; i < COUNT; i++) {
            if (MARKS[i * 3] == x && MARKS[i * 3 + 1] == y) {
                found = i;
                break;
            }
        }
        if (found == -1) {
            MARKS[COUNT * 3] = x;
            MARKS[COUNT * 3 + 1] = y;
            MARKS[COUNT * 3 + 2] = white;
            COUNT++;
        }
    }
    return COUNT;
}

/* 0x100d6003: removes all crosses */
void __cdecl marks_clear(void)
{
    COUNT = 0;
}
