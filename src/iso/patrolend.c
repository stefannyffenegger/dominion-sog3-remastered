/* The game logic, 0x100cc55c-0x100cda4a: whether a vehicle's patrol still ends somewhere it
 * can go, and planning a patrol again. Legs: 25 bytes each at +0x1e9 (start x, y, end x, y as floats, the direction). */
#include "iso_core.h"
#include "unitrel.h"
#include "sector.h"
#include "threatmap.h"
#include "patrol.h"
#include "aim.h"
#include "legbox.h"
#include "pathsmooth.h"
#include "patrolgeom.h"
#include "patrollegs.h"
#include "patrolend.h"

#define LEG(u, i) ((u) + 0x1e9 + (i) * 25)
#define crt_abs ORIG(int32_t(__cdecl *)(int32_t), 0x100f4f80)
#define OCC (I(uint32_t *, 0x1934))

/* the cell a step of `dir` (scaled by 0x101132c8) beyond (x, y) */
static uint32_t *cell_beyond(uint8_t *u, int32_t x, int32_t y, uint32_t dir, int32_t *cell)
{
    float v[2];
    int tx = x, ty = y, a, b;
    leg_vector(dir, v);
    tx += (int32_t)((long double)v[0] * G(float, 0x101132c8));
    ty += (int32_t)((long double)v[1] * G(float, 0x101132c8));
    *cell = IsoVTilePos(g_iso, &tx, &ty, &a, &b);
    (void)u;
    return &OCC[*cell];
}

/* a cell a vehicle can drive onto: not bit 14, and bits 13, 12, 0 and the object clear */
static int open_cell(uint32_t c)
{
    if (c >> 14 & 1)
        return 1;
    return !(c >> 13 & 1) && !(c >> 12 & 1) && !(c & 1) && !(c >> 16 & 0xfff);
}

/* 0x100cc696: whether the cell at (x, y) blocks the end of vehicle `u`'s patrol (1): not
 * when it is the vehicle's own cell or a cell with bits 12-14. A cell with a unit that is
 * not a bridge (id_is_bridge) blocks unless the next cell in direction `dir` is open (a
 * patrolling unit on a taken cell, +0x1cd bit 4, also sets the vehicle's +0x1cd bit 8); a
 * bridge blocks on a taken cell (bit 3). A blocked cell without an object (bit 0,
 * unless +0x10e bit 9) blocks unless the next cell is open. */
int32_t __cdecl patrol_end_free(uint8_t *u, int32_t x, int32_t y, uint32_t dir)
{
    int32_t r = 0, cell;
    int tx = x, ty = y, a, b;
    cell = IsoVTilePos(g_iso, &tx, &ty, &a, &b);
    if (P(int32_t, u, 0x56) == cell)
        return 0;
    uint32_t c = OCC[cell];
    if ((c >> 13 & 1) || (c >> 12 & 1) || (c >> 14 & 1))
        return 0;
    uint16_t obj = (uint16_t)(c >> 16 & 0xfff);
    if (obj) {
        if (!id_is_bridge((int16_t)obj)) {
            if ((c >> 3 & 1) && (int16_t)obj > 0 && I(uint8_t **, ISO_UNITS)[(int16_t)obj] &&
                (P(uint16_t, I(uint8_t **, ISO_UNITS)[(int16_t)obj], 0x1cd) >> 4 & 1))
                P(uint16_t, u, 0x1cd) |= 0x100;
            r = 1;
            uint32_t *n = cell_beyond(u, x, y, dir, &cell);
            if (P(int32_t, u, 0x56) != cell && open_cell(*n))
                r = 0;
        } else if (c >> 3 & 1) {
            r = 1;
        }
        return r;
    }
    if (!(c & 1) || (P(uint32_t, u, 0x10e) >> 9 & 1))
        return 0;
    r = 1;
    uint32_t *n = cell_beyond(u, x, y, dir, &cell);
    if (P(int32_t, u, 0x56) != cell && open_cell(*n))
        r = 0;
    return r;
}

/* 0x100cc55c: whether vehicle `u` has to plan its patrol again: 1 without legs (or more than
 * 15), else what 0x100cc696 says about the last leg's end, tried again one step back when
 * it says 0. The floats become ints by truncation (the original's _ftol). */
int32_t __cdecl vehicle_patrol_check(uint8_t *u)
{
    int16_t n = P(int16_t, u, 0x1e7);
    if (n <= 0 || n > 0xf)
        return 1;
    uint8_t *last = LEG(u, n - 1);
    int32_t x = (int32_t)(long double)P(float, last, 8);
    int32_t y = (int32_t)(long double)P(float, last, 0xc);
    uint8_t dir = P(uint8_t, last, 0x10);
    int32_t r = patrol_end_free(u, x, y, dir);
    if (r)
        return r;
    volatile float step = (float)leg_step(dir);
    float vec[2];
    leg_vector((uint8_t)((dir - 4) & 7), vec);
    x += (int32_t)((long double)vec[0] * step);
    y += (int32_t)((long double)vec[1] * step);
    return patrol_end_free(u, x, y, dir);
}

/* 0x100ccb2b: whether this game plans unit `u`'s patrol: in a network game only its owner
 * does */
int32_t __cdecl patrol_is_ours(uint8_t *u) { return !I(int32_t, 0x175) || unit_is_local_u(u); }

/* 0x100cc9ca: unit `u` plans its patrol again, unless it is already on its way (+0x1cd bit
 * 3): its cells give up their marks, and the patrol order starts afresh (keeping the old
 * way unless +0x1cd bit 5 or 8). When that works it is set up (+0x10e bits 2 and 25,
 * +0x1cd bit 3) and heads for its vector +0x11b (+0x360/+0x362) */
void __cdecl patrol_redo(uint8_t *u)
{
    if (!patrol_is_ours(u) || (P(uint16_t, u, 0x1cd) >> 3 & 1))
        return;
    occ_unit_lower(P(int16_t, u, 0x1cb), 1);
    int32_t keep = !((P(uint16_t, u, 0x1cd) >> 5 & 1) || (P(uint16_t, u, 0x1cd) >> 8 & 1));
    /* the original passes the id with the record pointer's upper half above it */
    uint32_t id = ((uint32_t)(uintptr_t)u & 0xffff0000) | P(uint16_t, u, 0x1cb);
    if (patrol_order(id, 0xffffffff, 0, 1, 1, keep, 0, 0) == 1) {
        P(uint32_t, u, 0x10e) |= 0x2000000;
        P(uint32_t, u, 0x10e) |= 4;
        P(uint16_t, u, 0x1cd) |= 8;
        P(int16_t, u, 0x360) = P(int16_t, I(uint8_t *, 0x1984) + P(int16_t, u, 0x11b) * 0x12, 4);
        P(int16_t, u, 0x362) = P(int16_t, I(uint8_t *, 0x1984) + P(int16_t, u, 0x11b) * 0x12, 6);
    }
}

/* the length of the whole patrol: where its last leg starts plus its length */
static float patrol_length(uint8_t *u)
{
    uint8_t *last = LEG(u, P(int16_t, u, 0x1e7) - 1);
    return (float)((long double)P(float, last, 0x15) + P(float, last, 0x11));
}

/* 0x100ccb6d: whether the patrols of vehicles `u` and `o` cross: their patrol boxes
 * (+0x1d7-+0x1e3, grown by 0x101132cc) must overlap (an unordered compare counts as
 * apart), both must have legs, and then any pair of legs meeting (`vehicle_legs_meet`) counts */
int32_t __cdecl patrols_cross(uint8_t *u, uint8_t *o)
{
    volatile float hw, hh, ow, oh, dx, dy, ulen, olen;
    hw = (float)((long double)P(float, u, 0x1d7) + G(float, 0x101132cc));
    hh = (float)((long double)P(float, u, 0x1db) + G(float, 0x101132cc));
    ow = (float)((long double)P(float, o, 0x1d7) + G(float, 0x101132cc));
    oh = (float)((long double)P(float, o, 0x1db) + G(float, 0x101132cc));
    dx = (float)aim_fabs((float)((long double)P(float, u, 0x1df) - P(float, o, 0x1df)));
    dy = (float)aim_fabs((float)((long double)P(float, u, 0x1e3) - P(float, o, 0x1e3)));
    if (!((long double)ow + hw >= (long double)dx) || !((long double)oh + hh >= (long double)dy))
        return 0;
    if (!P(int16_t, u, 0x1e7) || !P(int16_t, o, 0x1e7))
        return 0;
    ulen = patrol_length(u);
    olen = patrol_length(o);
    for (int32_t j = 0; j < P(int16_t, u, 0x1e7); j++) {
        float a0[2] = {P(float, LEG(u, j), 0), P(float, LEG(u, j), 4)};
        float a1[2] = {P(float, LEG(u, j), 8), P(float, LEG(u, j), 0xc)};
        for (int32_t k = 0; k < P(int16_t, o, 0x1e7); k++) {
            float b0[2] = {P(float, LEG(o, k), 0), P(float, LEG(o, k), 4)};
            float b1[2] = {P(float, LEG(o, k), 8), P(float, LEG(o, k), 0xc)};
            if (vehicle_legs_meet(u, a0, a1, ulen, j, o, b0, b1, olen, k) == 1)
                return 1;
        }
    }
    return 0;
}

#define LO G(float, 0x10113264)
#define HI G(float, 0x10113268)
/* a fraction within the segment, as the x87 tests take it (unordered is outside) */
static int within(float t) { return t >= LO && !(t > HI); }

/* moves the segment p-q back and forward along direction `dir`, by its step times
 * 0x101132b8 (the first product is used unrounded for p's x, as the original does) */
static void stretch(uint32_t dir, float *p, float *q)
{
    float v[2];
    leg_vector(dir, v);
    long double k = leg_step(dir) * G(float, 0x101132b8);
    volatile float kf = (float)k;
    p[0] = (float)(-(k * v[0]) + p[0]);
    p[1] = (float)(-((long double)v[1] * kf) + p[1]);
    q[0] = (float)((long double)v[0] * kf + q[0]);
    q[1] = (float)((long double)v[1] * kf + q[1]);
}

static int32_t unit_size(uint8_t *u) { return P(uint16_t, u, 0xb8) > P(uint16_t, u, 0xba) ? P(uint16_t, u, 0xb8) : P(uint16_t, u, 0xba); }

/* where on its patrol unit `u` is at fraction `t` of leg `i`: the leg's length times `t`
 * plus where the leg starts (+0x11/+0x15) */
static float at_fraction(uint8_t *u, int32_t i, float t)
{
    uint8_t *l = LEG(u, i);
    return (float)((long double)P(float, l, 0x11) * t + P(float, l, 0x15));
}

/* right-angled legs crossing: the slower vehicle (by +0x1d3; `u` when `o` is faster or
 * unordered) also gets +0x1cd bit 8 and plans first, then the other */
static void cross_replan(uint8_t *u, uint8_t *o)
{
    if (!((long double)P(float, o, 0x1d3) >= (long double)P(float, u, 0x1d3))) {
        P(uint16_t, u, 0x1cd) |= 0x100;
        patrol_redo(u);
        patrol_redo(o);
    } else {
        P(uint16_t, o, 0x1cd) |= 0x100;
        patrol_redo(o);
        patrol_redo(u);
    }
}

/* 0x100cce21: whether leg `i` of vehicle `u` (`a0` to `a1`) meets leg `j` of vehicle `o`
 * (`b0` to `b1`), for `patrols_cross`; when they do, one or both plan their patrols again
 * (`patrol_redo`). `ulen`, `olen` are the patrol lengths.
 * Same direction: the vehicle behind (`u` unless `b0` is behind `a0`, `leg_side`) is A,
 * the other B. A's leg against B's end widened across the direction: on the line and
 * within the leg, B plans again when A stands at its stop (+0x1cd bit 3) or A's place
 * there is within the larger vehicle size of A's patrol length; on the line past the leg's
 * end, B plans again when A stands at its stop, else B's leg is tried against A's end
 * widened the same way (with A's whole leg).
 * At right angles (4 apart): as `legs_meet`, and then `cross_replan`.
 * Other directions: both legs stretched; when they cross within both, the other plans
 * again when one stands at its stop, else when their places there (or times, over the
 * speeds +0x1d3) are close as in `legs_meet`, the one further along plans again (`o`,
 * unless `o`'s place is lower or unordered). */
int32_t __cdecl vehicle_legs_meet(uint8_t *u, float *a0, float *a1, float ulen, int32_t i, uint8_t *o, float *b0,
                                  float *b1, float olen, int32_t j)
{
    float p[2] = {a0[0], a0[1]}, q[2] = {a1[0], a1[1]}, r[2], w[2], t1 = 0, t2 = 0;
    int32_t met = 0;
    uint8_t d1 = P(uint8_t, LEG(u, i), 0x10), d2 = P(uint8_t, LEG(o, j), 0x10);
    int32_t diff = crt_abs((int32_t)d1 - (int32_t)d2);
    if (diff == 0) {
        volatile float s1 = (float)unit_size(u), s2 = (float)unit_size(o);
        volatile float size = s2 < s1 ? s1 : s2;
        uint8_t *A, *B;
        float ap0[2], ap1[2], bp0[2], bp1[2], alen;
        int32_t ai, bj;
        if (leg_side(a0, b0, d1) == 1) {
            A = u, B = o, alen = ulen, ai = i, bj = j;
            ap0[0] = a0[0], ap0[1] = a0[1], ap1[0] = a1[0], ap1[1] = a1[1];
            bp0[0] = b0[0], bp0[1] = b0[1], bp1[0] = b1[0], bp1[1] = b1[1];
        } else {
            A = o, B = u, alen = olen, ai = j, bj = i;
            ap0[0] = b0[0], ap0[1] = b0[1], ap1[0] = b1[0], ap1[1] = b1[1];
            bp0[0] = a0[0], bp0[1] = a0[1], bp1[0] = a1[0], bp1[1] = a1[1];
        }
        (void)bj;
        int again = 0;
        r[0] = bp1[0];
        r[1] = bp1[1];
        leg_widen(d1, r, w);
        segment_cross(&t1, &t2, ap0, ap1, r, w);
        if (within(t2)) {
            if (within(t1)) {
                if (P(uint16_t, A, 0x1cd) >> 3 & 1) {
                    met = 1;
                    patrol_redo(B);
                } else {
                    volatile float at = at_fraction(A, ai, t1);
                    if (!(aim_fabs((float)((long double)alen - at)) >= (long double)size)) {
                        met = 1;
                        patrol_redo(B);
                    }
                }
            } else if (t1 > HI) {
                if (P(uint16_t, A, 0x1cd) >> 3 & 1) {
                    met = 1;
                    patrol_redo(B);
                } else {
                    again = 1;
                }
            }
        }
        if (again == 1) {
            r[0] = ap1[0];
            r[1] = ap1[1];
            leg_widen(d1, r, w);
            segment_cross(&t1, &t2, bp0, bp1, r, w);
            if (within(t2) && within(t1)) {
                uint8_t *l = LEG(A, ai);
                volatile float whole = (float)((long double)P(float, l, 0x15) + P(float, l, 0x11));
                if (!(aim_fabs((float)((long double)alen - whole)) >= (long double)size)) {
                    met = 1;
                    patrol_redo(B);
                }
            }
        }
        return met;
    }
    if (diff == 4) {
        r[0] = b1[0];
        r[1] = b1[1];
        leg_widen(d1, r, w);
        segment_cross(&t1, &t2, p, q, r, w);
        if (within(t1) && within(t2)) {
            met = 1;
            cross_replan(u, o);
        }
        if (within(t2) && !met) {
            p[0] = a1[0];
            p[1] = a1[1];
            r[0] = b0[0];
            r[1] = b0[1];
            w[0] = b1[0];
            w[1] = b1[1];
            leg_widen(d1, p, q);
            segment_cross(&t1, &t2, p, q, r, w);
            if (within(t1) && within(t2)) {
                met = 1;
                cross_replan(u, o);
            }
        }
        return met;
    }
    stretch(d1, p, q);
    r[0] = b0[0];
    r[1] = b0[1];
    w[0] = b1[0];
    w[1] = b1[1];
    stretch(d2, r, w);
    segment_cross(&t1, &t2, p, q, r, w);
    if (!within(t1) || !within(t2))
        return 0;
    if (P(uint16_t, u, 0x1cd) >> 3 & 1) {
        patrol_redo(o);
        return 1;
    }
    if (P(uint16_t, o, 0x1cd) >> 3 & 1) {
        patrol_redo(u);
        return 1;
    }
    volatile float at1 = at_fraction(u, i, t1), at2 = at_fraction(o, j, t2);
    volatile float s1 = (float)unit_size(u), s2 = (float)unit_size(o);
    volatile float size = s2 < s1 ? s1 : s2;
    float hu = P(float, u, 0x1d3), ho = P(float, o, 0x1d3);
    volatile float slow = hu <= ho || hu != hu || ho != ho ? hu : ho;
    volatile float q1 = (float)((long double)at1 / hu);
    long double q2 = (long double)at2 / ho;
    volatile float apart = (float)aim_fabs((float)(q1 - q2));
    if (!(aim_fabs((float)((long double)at1 - at2)) >= (long double)size) ||
        !((long double)apart * slow >= (long double)size)) {
        met = 1;
        if (!((long double)at2 >= (long double)at1))
            patrol_redo(u);
        else
            patrol_redo(o);
    }
    return met;
}

/* 0x100d2552: unit `id`'s patrol redone when it patrols (+0x1cd bit 0). Not reached by a
 * test. */
void __cdecl unit_patrol_redo(int16_t id)
{
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
    if (u && (P(uint16_t, u, 0x1cd) & 1))
        patrol_redo(u);
}
