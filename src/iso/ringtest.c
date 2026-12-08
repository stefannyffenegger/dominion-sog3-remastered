/* The game logic, 0x100dde66-0x100ddf63 and 0x100ddf7f: the two tests of a ring entry, and
 * the free cells of a ring. */
#include "iso_core.h"
#include "ringinit.h"
#include "ringtest.h"

/* 0x100dde66: whether (x, y), relative to the map's centre, lies inside the map */
int32_t __cdecl ring_point_free(int32_t x, int32_t y)
{
    x += I(int32_t, 0xd709);
    y += I(int32_t, 0xd71e);
    return x > 0 && I(int32_t, 0xd6f1) > x && y > 0 && I(int32_t, 0xd6f5) > y;
}

/* 0x100ddeda: whether map cell `c` is taken: blocked (bits 0, 2, 3), holding an object
 * (bits 16-27) or marked by a unit (bit 28) */
int32_t __cdecl ring_cell_taken(int32_t c)
{
    uint32_t v = IP(uint32_t *, 0x1934)[c];
    return (v & 1) || (v >> 3 & 1) || (v >> 16 & 0xfff) || (v >> 2 & 1) || (v >> 28 & 1);
}

#define RING(n, k) (((int32_t *)ORIG_PTR(0x10181328))[(n) * 4 + (k)])

/* 0x100ddf7f: up to `max` free cells of ring `n` around the point `at` ({x, y}): their
 * points go to `out` ({x, y} pairs, in ring order). The number found */
int32_t __cdecl ring_cells(int32_t *at, int32_t n, int32_t *out, int32_t max)
{
    int32_t x = at[0], y = at[1], row;
    int32_t base = tile_corner(&x, &y, &row);
    int even = (row & 1) == 0, found = 0;
    for (int32_t i = 0; i < RING(n, 1); i++) {
        const uint8_t *t = (const uint8_t *)(uintptr_t)RING(n, even ? 2 : 3);
        if (found >= max)
            break;
        if (!ring_cell_taken(P(int32_t, t, i * 8) + base)) {
            out[found * 2] = P(int16_t, t, i * 8 + 4) + at[0];
            out[found * 2 + 1] = P(int16_t, t, i * 8 + 6) + at[1];
            found++;
        }
    }
    return found;
}
