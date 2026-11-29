/* The game logic, 0x100d01d7-0x100d0e81: a computer unit's patrol fields, and whether a
 * stuck soldier's way is clear. */
#include "iso_core.h"
#include "aim.h"
#include "legbox.h"
#include "pathsmooth.h"
#include "patrolgeom.h"
#include "patrollegs.h"
#include "soldierway.h"

/* 0x100d01d7: clears a unit's computer patrol (+0x1cd bit 5, +0x382-+0x388) */
void __cdecl ai_patrol_clear(uint8_t *u)
{
    P(uint16_t, u, 0x1cd) &= 0xffdf;
    P(int16_t, u, 0x382) = 0;
    P(int16_t, u, 0x384) = 0;
    P(int16_t, u, 0x386) = -1;
    P(int16_t, u, 0x388) = -1;
}

#define LEG(u, i) ((u) + 0x1e9 + (i) * 25)
#define sectors_near ORIG(int32_t(__cdecl *)(uint8_t *, uint8_t *), 0x100ce197)
#define aim_fabs ORIG(long double(__cdecl *)(float), 0x1008cdd0)
#define crt_sqrt ORIG(long double(__cdecl *)(double), 0x100f4dd0)
#define crt_abs ORIG(int32_t(__cdecl *)(int32_t), 0x100f4f80)

/* the length of the whole patrol: where its last leg starts plus its length */
static float patrol_length(uint8_t *u)
{
    uint8_t *last = LEG(u, P(int16_t, u, 0x1e7) - 1);
    return (float)((long double)P(float, last, 0x15) + P(float, last, 0x11));
}

/* 0x100d0270: whether the patrol of unit `u` meets that of another patrolling unit (not a
 * soldier) near it whose patrol box (+0x1d7-+0x1e3, grown by 8) overlaps its own: at once
 * when that unit stands at its stop (+0x1cd bit 3), else when two of their legs meet
 * (`legs_meet`) */
int32_t __cdecl patrols_collide(uint8_t *u)
{
    if (!P(int16_t, u, 0x1e7))
        return 0;
    volatile float hw, hh, ow, oh, dx, dy, ulen, olen;
    hw = (float)((long double)P(float, u, 0x1d7) + G(float, 0x101132cc));
    hh = (float)((long double)P(float, u, 0x1db) + G(float, 0x101132cc));
    int32_t r = 0;
    int32_t n = I(int32_t, 0x1b43);
    for (int32_t i = 0; i < n; i++) {
        uint8_t *o = I(uint8_t **, ISO_UNITS)[I(int32_t *, 0xd67a)[i]];
        if (!o || o == u || !(P(uint16_t, o, 0x1cd) & 1) || !P(int16_t, o, 0x1e7) || P(uint16_t, o, 0x28) == 1)
            continue;
        if (!sectors_near(u, o))
            continue;
        ow = (float)((long double)P(float, o, 0x1d7) + G(float, 0x101132cc));
        oh = (float)((long double)P(float, o, 0x1db) + G(float, 0x101132cc));
        dx = (float)aim_fabs((float)((long double)P(float, u, 0x1df) - P(float, o, 0x1df)));
        dy = (float)aim_fabs((float)((long double)P(float, u, 0x1e3) - P(float, o, 0x1e3)));
        /* (as the x87 compares: an unordered result skips the unit) */
        if (!((long double)ow + hw >= (long double)dx))
            continue;
        if (!((long double)oh + hh >= (long double)dy))
            continue;
        if (P(uint16_t, o, 0x1cd) >> 3 & 1)
            return 1;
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
                r = legs_meet(u, a0, a1, ulen, j, o, b0, b1, olen, k);
                if (r == 1)
                    return 1;
            }
        }
    }
    return r;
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

/* 0x100d0622: whether leg `i` of unit `u` (from `a0` to `a1`) meets leg `j` of unit `o`
 * (`b0` to `b1`). Legs in the same direction meet when `b0` is not ahead of `a0`
 * (`leg_side`) and the units are no further apart than the leg's step times 0x101132f8.
 * Legs at right angles (4 apart) meet when `a0`-`a1` crosses `b0` widened across the
 * direction, or else, when the crossing lies on that line, when `a1` widened crosses
 * `b0`-`b1` (which also sets +0x1cd bit 8). Other legs, both stretched along their
 * direction, meet when they cross at points the two units reach (the leg's length times
 * the fraction plus its start, +0x11/+0x15) within the larger unit size (+0xb8/+0xba)
 * of each other, or at times (divided by the speeds +0x1d3) within that size over the
 * lower speed. The 4th and 9th arguments are not read. */
int32_t __cdecl legs_meet(uint8_t *u, float *a0, float *a1, float ulen, int32_t i, uint8_t *o, float *b0, float *b1,
                          float olen, int32_t j)
{
    (void)ulen;
    (void)olen;
    float p[2] = {a0[0], a0[1]}, q[2] = {a1[0], a1[1]}, r[2], w[2], t1 = 0, t2 = 0;
    int32_t met = 0;
    uint8_t d1 = P(uint8_t, u, 0x1f9 + i * 25), d2 = P(uint8_t, o, 0x1f9 + j * 25);
    int32_t diff = crt_abs((int32_t)d1 - (int32_t)d2);
    if (diff == 0) {
        if (leg_side(a0, b0, d1) == 1)
            return 0;
        volatile float step = (float)leg_step(d1);
        int32_t dx = P(int16_t, u, 0x52) - P(int16_t, o, 0x52), dy = P(int16_t, u, 0x54) - P(int16_t, o, 0x54);
        volatile float dist = (float)crt_sqrt((double)(dy * dy + dx * dx));
        return (long double)step * G(float, 0x101132f8) >= (long double)dist;
    }
    if (diff == 4) {
        r[0] = b1[0];
        r[1] = b1[1];
        leg_widen(d1, r, w);
        segment_cross(&t1, &t2, p, q, r, w);
        if (within(t1) && within(t2))
            met = 1;
        if (within(t2) && !met) {
            p[0] = a1[0];
            p[1] = a1[1];
            r[0] = b0[0];
            r[1] = b0[1];
            w[0] = b1[0];
            w[1] = b1[1];
            leg_widen(d1, p, q);
            segment_cross(&t1, &t2, p, q, r, w);
            if (within(t1) && within(t2))
                met = 1;
            if (met == 1)
                P(uint16_t, u, 0x1cd) |= 0x100;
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
    uint8_t *l1 = u + 0x1e9 + i * 25, *l2 = o + 0x1e9 + j * 25;
    volatile float at1 = (float)((long double)P(float, l1, 0x11) * t1 + P(float, l1, 0x15));
    volatile float at2 = (float)((long double)P(float, l2, 0x11) * t2 + P(float, l2, 0x15));
    int32_t s1 = P(uint16_t, u, 0xb8) > P(uint16_t, u, 0xba) ? P(uint16_t, u, 0xb8) : P(uint16_t, u, 0xba);
    int32_t s2 = P(uint16_t, o, 0xb8) > P(uint16_t, o, 0xba) ? P(uint16_t, o, 0xb8) : P(uint16_t, o, 0xba);
    volatile float size = (float)s1 < (float)s2 ? (float)s2 : (float)s1;
    float h1 = P(float, u, 0x1d3), h2 = P(float, o, 0x1d3);
    volatile float slow = h2 <= h1 || h2 != h2 || h1 != h1 ? h2 : h1;
    volatile float q1 = (float)((long double)at1 / h1);
    long double q2 = (long double)at2 / h2;
    volatile float apart = (float)aim_fabs((float)(q1 - q2));
    if (!(aim_fabs((float)((long double)at1 - at2)) >= (long double)size) ||
        !((long double)apart * slow >= (long double)size))
        met = 1;
    return met;
}
