/* The game logic, 0x100cda4a-0x100cdc9f: patrol leg geometry by direction (0-7; the
 * points are {x, y} floats). */
#include "iso_core.h"
#include "patrolgeom.h"

#define HALF G(float, 0x101132d0) /* 10.0 */

/* 0x100cda4a: 2 when point `b` lies ahead of point `a` along direction `dir` (0, 1, 7: x
 * up; 2: y up; 3-5: x down; 6: y down), else 1. (Directions 2-5 also count an unordered
 * comparison as ahead, as the x87 test does.) */
int32_t __cdecl leg_side(float *a, float *b, uint8_t dir)
{
    int32_t r = 1;
    switch (dir) {
    case 0:
    case 1:
    case 7:
        if (a[0] < b[0])
            r = 2;
        break;
    case 2:
        if (!(a[1] >= b[1]))
            r = 2;
        break;
    case 3:
    case 4:
    case 5:
        if (!(b[0] >= a[0]))
            r = 2;
        break;
    case 6:
        if (b[1] < a[1])
            r = 2;
        break;
    }
    return r;
}

/* 0x100cdb3a: spreads point `a` into a 20-wide crossing across direction `dir`: `b` gets
 * the far side and `a` moves to the near side, 10 each way */
void __cdecl leg_widen(uint8_t dir, float *a, float *b)
{
    switch (dir) {
    case 0:
    case 4:
        b[0] = a[0];
        b[1] = a[1] + HALF;
        a[1] = a[1] - HALF;
        break;
    case 1:
    case 5:
        b[0] = a[0] - HALF;
        b[1] = a[1] + HALF;
        a[0] = a[0] + HALF;
        a[1] = a[1] - HALF;
        break;
    case 2:
    case 6:
        b[0] = a[0] + HALF;
        b[1] = a[1];
        a[0] = a[0] - HALF;
        break;
    case 3:
    case 7:
        b[0] = a[0] + HALF;
        b[1] = a[1] + HALF;
        a[0] = a[0] - HALF;
        a[1] = a[1] - HALF;
        break;
    }
}
