/* The game logic, 0x100b95dd-0x100b9ade: trimming the end of a unit's path (the vectors at
 * iso+0x1984, 0x12 bytes: +4/+6 the point, +9 the direction, +0xe the next). */
#include "iso_core.h"
#include "tilepos.h"
#include "pathlink.h"
#include "pathnodes.h"
#include "pathtrim.h"

#define VEC(k) (IP(uint8_t *, 0x1984) + (k) * 0x12)
#define DIR(k) G(int32_t, 0x10158c68 + P(uint8_t, VEC(k), 9) * 4)
#define STEP(d, row, k) (*((const int8_t *)ORIG_PTR(0x1013b468) + (d) * 4 + ((row) & 1) * 2 + (k)))

/* the vector before `k` on unit `u`'s path, or -1 when `k` is the first */
static int32_t before(uint8_t *u, int32_t k)
{
    if (P(int16_t, u, 0x113) == k)
        return -1;
    int32_t b = P(int16_t, u, 0x113);
    while (P(int16_t, VEC(b), 0xe) != k)
        b = P(int16_t, VEC(b), 0xe);
    return b;
}

/* 0x100b95dd: the path's last point is pulled back along its direction, up to 10 cells,
 * while the cell it is on is the unit's own (+0x17d in the cell's bits 16-27); reaching
 * the point before it drops the last vector and carries on from there. The unit's target
 * point (+0x70/+0x72) and its vector +0x11b follow */
void __cdecl path_trim_end(uint32_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (!u || P(int16_t, u, 0x113) <= 0)
        return;
    int32_t last = P(int16_t, u, 0x113);
    while (P(int16_t, VEC(last), 0xe) > 0)
        last = P(int16_t, VEC(last), 0xe);
    int32_t prev = before(u, last);
    int cx = P(int16_t, VEC(last), 4), ta, tb;
    uint32_t cy = (uint32_t)P(int16_t, VEC(last), 6);
    int32_t px = cx, py = (int32_t)cy, tx, ty;
    IsoVTilePosC(g_iso, &cx, &cy, &ta, &tb);
    if (prev < 1) {
        tx = P(int16_t, u, 0x52);
        ty = P(int16_t, u, 0x54);
    } else {
        tx = P(int16_t, VEC(prev), 4);
        ty = P(int16_t, VEC(prev), 6);
    }
    for (int n = 0; n < 10; n++) {
        uint32_t cell = IP(uint32_t *, 0x1934)[(cy << (I(uint8_t, 0x1aa0) & 0x1f)) + (uint32_t)cx];
        if (((cell >> 16) & 0xfff) != P(uint16_t, u, 0x17d))
            return;
        cx += STEP(DIR(last), cy, 0);
        cy += (uint32_t)STEP(DIR(last), cy, 1);
        px += G(int32_t, 0x10158ca8 + DIR(last) * 8);
        py += G(int32_t, 0x10158cac + DIR(last) * 8);
        P(int16_t, u, 0x70) = (int16_t)px;
        P(int16_t, VEC(last), 4) = P(int16_t, u, 0x70);
        P(int16_t, u, 0x72) = (int16_t)py;
        P(int16_t, VEC(last), 6) = P(int16_t, u, 0x72);
        if (tx == px && ty == py) {
            if (prev < 0)
                return;
            vector_link(prev, -3, 0);
            vector_free((uint32_t)last);
            last = prev;
            prev = before(u, last);
            cx = P(int16_t, VEC(last), 4);
            cy = (uint32_t)P(int16_t, VEC(last), 6);
            px = cx;
            py = (int32_t)cy;
            IsoVTilePosC(g_iso, &cx, &cy, &ta, &tb);
            if (prev < 1) {
                tx = P(int16_t, u, 0x52);
                ty = P(int16_t, u, 0x54);
            } else {
                tx = P(int16_t, VEC(prev), 4);
                ty = P(int16_t, VEC(prev), 6);
            }
        }
    }
    P(int16_t, VEC(P(int16_t, u, 0x11b)), 4) = (int16_t)px;
    P(int16_t, VEC(P(int16_t, u, 0x11b)), 6) = (int16_t)py;
}
