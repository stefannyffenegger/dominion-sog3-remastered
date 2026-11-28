/* The game logic, 0x10085e60-0x10086c07: an aircraft's flight record (0x124 bytes at unit
 * +0x39d). Floats: +0x18/+0x1c the position, +0x20 the altitude, +0x2c/+0x30 the point it
 * heads for, +0x34 the heading angle, +0x38/+0x3c the direction, +0x40 the facing vector,
 * +0x48 the angle to the target, +0x4c the vector to the target, +0xcc-+0xd8 speeds and
 * rates from the unit type (/ 0x101130fc), +0xe0 a turn allowance. Ints: +0xac, +0xb0, +0xb4
 * the turn (0 none, 1, 2), +0xb8, +0xbc the bank side (1, 2), +0xc0, +0xc4 the flight state
 * (4 and 9 at rest), +0xf0/+0xf4 the home point, +0xf8. The float math follows the
 * original's x87 code. */
#include "iso_core.h"
#include "vecscore.h"
#include "aim.h"
#include "debugtime.h"
#include "flight.h"

#define home_find ORIG(uint32_t(__cdecl *)(uint32_t, int32_t *, int32_t *, int), 0x1008bd1f)
#define home_assign ORIG(void(__cdecl *)(uint16_t, uint16_t, int), 0x1008c25f)
#define flight_set_speed ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x1008a0c1)
#define vec_rotate ORIG(void(__cdecl *)(float *, float), 0x1008cb50)
#define crt_sqrt ORIG(long double(__cdecl *)(double), 0x100f4dd0)

#define UNIT(id) (I(uint8_t **, ISO_UNITS)[(id) & 0xffff])
#define REC(u) P(uint8_t *, u, 0x39d)
#define F(r, o) P(float, r, o)
#define N(r, o) P(int32_t, r, o)
#define TENTH 0x3dcccccd

/* 0x10085e60: allocates and resets a unit's flight record */
uint8_t *__cdecl flight_alloc(uint32_t unit)
{
    uint8_t *r = winmalloc(0x124, 0);
    if (r) {
        REC(UNIT(unit)) = r;
        flight_reset(unit);
    }
    return r;
}

/* 0x10085f0a: the record's starting values; the unit takes a home pad if one is free */
void __cdecl flight_reset(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    uint8_t *r = REC(u);
    uint8_t *type = P(uint8_t *, u, 0x32);
    float div = G(float, 0x101130fc);
    N(r, 0x10) = 0;
    N(r, 0x14) = 0;
    F(r, 0x18) = (float)P(int16_t, u, 0x52);
    F(r, 0x1c) = (float)P(int16_t, u, 0x54);
    N(r, 0x20) = 0;
    N(r, 0x24) = TENTH;
    N(r, 0x28) = TENTH;
    N(r, 0x2c) = 0;
    N(r, 0x30) = 0;
    N(r, 0x108) = TENTH;
    N(r, 0x10c) = TENTH;
    N(r, 0x54) = 0;
    N(r, 0x58) = 0;
    N(r, 0x34) = 0;
    N(r, 0x38) = 0x3f800000;
    N(r, 0x3c) = 0;
    N(r, 0x40) = 0x3f800000;
    N(r, 0x44) = 0;
    N(r, 0x4c) = 0;
    N(r, 0x50) = 0;
    N(r, 0xb0) = 0;
    N(r, 0xb4) = 0;
    N(r, 0xb8) = 0;
    N(r, 0xc0) = 0;
    N(r, 0xc4) = 9;
    N(r, 0x48) = 0;
    N(r, 0xc8) = 0;
    N(r, 0xac) = 0;
    F(r, 0xcc) = (float)((long double)P(int32_t, type, 0x94) / div);
    F(r, 0xd0) = (float)((long double)P(int32_t, type, 0xa0) / div);
    F(r, 0xd4) = (float)((long double)P(int32_t, type, 0x98) / div);
    F(r, 0xd8) = (float)((long double)P(int32_t, type, 0x9c) / div);
    F(r, 0xec) = (float)P(int32_t, type, 0xc8);
    N(r, 0xdc) = 0;
    N(r, 0xe0) = 0;
    N(r, 0xe4) = 0x42200000;
    N(r, 0xe8) = 0x42c80000;
    N(r, 0x0c) = 0;
    N(r, 0xf0) = (int32_t)0xffff8300;
    N(r, 0xf4) = (int32_t)0xffff8300;
    N(r, 0xbc) = 0;
    N(r, 0xf8) = 0;
    N(r, 0xfc) = TENTH;
    N(r, 0x100) = TENTH;
    N(r, 0x104) = 0;
    int32_t a, b;
    uint16_t pad = (uint16_t)home_find(P(uint8_t, u, 0x14), &a, &b, 0);
    if (pad)
        home_assign((uint16_t)unit, pad, 0);
    N(r, 0x110) = TENTH;
    N(r, 0x114) = TENTH;
    N(r, 0x118) = 0;
    N(r, 0x11c) = TENTH;
    N(r, 0x120) = TENTH;
    flight_set_speed_from_type(unit);
}

/* 0x10086265 */
void __cdecl flight_set_speed_from_type(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    if (u)
        flight_set_speed(unit, P(uint8_t, u, 0x79) * 6);
}

/* 0x100862c7: unless at rest, the aircraft turns for its home point (+0xf0/+0xf4). If the
 * point lies inside its turning circle it first flies on past it. */
void __cdecl flight_head_home(uint32_t unit)
{
    uint8_t *r = REC(UNIT(unit));
    if (!r || N(r, 0xc4) == 4 || N(r, 0xc4) == 9)
        return;
    int32_t pt[2] = { N(r, 0xf0), N(r, 0xf4) };
    F(r, 0x2c) = (float)pt[0];
    F(r, 0x30) = (float)pt[1];
    N(r, 0xdc) = 0;
    N(r, 0x54) = 0;
    N(r, 0x58) = 0;
    flight_set_b8(r, 0);
    flight_set_state(r, 4);
    flight_set_bank(r, 0);
    flight_set_f8(r, 0);
    N(r, 0xfc) = TENTH;
    N(r, 0x100) = TENTH;
    N(r, 0x110) = TENTH;
    N(r, 0x114) = TENTH;
    N(r, 0x118) = 0;
    N(r, 0x11c) = TENTH;
    N(r, 0x120) = TENTH;
    float radius;
    if (flight_circle_check(unit, pt, &radius) == 1) {
        flight_set_turn(r, 0);
        F(r, 0x2c) = (float)((long double)1.25f * radius * F(r, 0x38) + F(r, 0x2c));
        F(r, 0x30) = (float)((long double)1.25f * radius * F(r, 0x3c) + F(r, 0x30));
        flight_set_state(r, 2);
        flight_pick_turn(unit);
    } else {
        int32_t turn = N(r, 0xb4);
        flight_pick_turn(unit);
        if (turn != 0 && N(r, 0xb4) != turn)
            flight_set_b0(r, 1);
        N(r, 0xc8) = N(r, 0x34);
        flight_pick_bank(unit);
    }
}

/* 0x100864f7-0x10086583, 0x10086b39, 0x10086b55: setters */
void __cdecl flight_set_b0(uint8_t *r, int32_t v) { N(r, 0xb0) = v; }
void __cdecl flight_set_turn(uint8_t *r, int32_t v) { N(r, 0xb4) = v; }
void __cdecl flight_set_b8(uint8_t *r, int32_t v) { N(r, 0xb8) = v; }
void __cdecl flight_set_bank(uint8_t *r, int32_t v) { N(r, 0xbc) = v; }
void __cdecl flight_set_state(uint8_t *r, int32_t v) { N(r, 0xc4) = v; }
void __cdecl flight_set_f8(uint8_t *r, int32_t v) { N(r, 0xf8) = v; }
void __cdecl flight_set_ac(uint8_t *r, int32_t v) { N(r, 0xac) = v; }
void __cdecl flight_set_e0(uint8_t *r, int32_t v) { N(r, 0xe0) = v; }

/* 0x1008659f: bank side 1 or 2 by the parity of the unit id plus its +0x79 */
void __cdecl flight_pick_bank(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    flight_set_bank(REC(u), (((unit & 0xffff) + P(uint8_t, u, 0x79)) & 1) == 0 ? 1 : 2);
}

/* the distance from the point beside the aircraft (its direction turned by `angle`, scaled
 * by `side`) to `pt`. The y offset is used once unrounded and once rounded to float, as the
 * original's x87 code did. */
static float side_distance(const uint8_t *r, const int32_t *pt, float side, float angle)
{
    float v[2] = { F(r, 0x38), F(r, 0x3c) };
    vec_rotate(v, angle);
    float sx = (float)((long double)v[0] * side + F(r, 0x18));
    long double ey = (long double)v[1] * side + F(r, 0x1c);
    float sy = (float)ey;
    long double y = pt[1], x = pt[0];
    long double sq = (ey - y) * (sy - y) + (sx - x) * (sx - x);
    return (float)crt_sqrt((double)sq);
}

/* 0x10086628: *radius = the turning radius (0x10113108 / turn rate * speed / 0x1011310c).
 * 1 (and the radius scaled by 0x1011311c) when `pt` is that close and lies within the
 * turning circle on either side. */
int32_t __cdecl flight_circle_check(uint32_t unit, const int32_t *pt, float *radius)
{
    uint8_t *r = REC(UNIT(unit));
    *radius = (float)((long double)G(float, 0x10113108) / F(r, 0xd4) * F(r, 0xcc) / G(float, 0x1011310c));
    long double dx = (long double)pt[0] - F(r, 0x18);
    long double dy = (long double)pt[1] - F(r, 0x1c);
    long double d = crt_sqrt((double)(dx * dx + dy * dy));
    if (d >= *radius)
        return 0;
    float side = (float)((long double)*radius * G(float, 0x10113110));
    if ((long double)side + G(float, 0x10113118) > side_distance(r, pt, side, 90.0f) ||
        (long double)side + G(float, 0x10113118) > side_distance(r, pt, side, 270.0f)) {
        iso_debug_print();
        *radius = (float)((long double)*radius * G(float, 0x1011311c));
        return 1;
    }
    return 0;
}

/* 0x100868b9: which way to turn for the target point (+0x4c, +0x48). In network games
 * (iso +0x175) a unit with +0x196 = 0x18 leans 120 degrees one way or the other. */
void __cdecl flight_pick_turn(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    uint8_t *r = REC(u);
    float lean = 0.0f;
    if (I(int32_t, 0x175) == 1 && P(uint8_t, u, 0x196) == 0x18)
        lean = (((unit & 0xffff) + P(uint16_t, u, 0x17d)) & 1) == 0 ? 120.0f : -120.0f;
    float *zero = &G(float, 0x10149078);
    if (N(r, 0xc4) == 7) {
        flight_aim(unit);
        F(r, 0x48) = (float)vec_angle(zero, &F(r, 0x4c));
        float a = (float)vec_angle(&F(r, 0x38), &F(r, 0x4c));
        flight_set_turn(r, !((long double)lean + G(float, 0x1011312c) >= a) ? 1 : 2);
        return;
    }
    flight_aim(unit);
    F(r, 0x48) = (float)vec_angle(zero, &F(r, 0x4c));
    long double v = vec_angle(&F(r, 0x38), &F(r, 0x4c));
    float a = (float)v;
    /* the x87 "equal" tests also hold for a NaN */
    if (!(v < G(float, 0x101130f0) || v > G(float, 0x101130f0)) ||
        !(a < G(float, 0x10113108) || a > G(float, 0x10113108))) {
        flight_set_ac(r, 0);
        flight_set_b0(r, 0);
        flight_set_turn(r, 0);
        flight_set_e0(r, 0);
    } else if (flight_turn_limit(r) > a || !(G(float, 0x10113108) - flight_turn_limit(r) >= a)) {
        flight_set_ac(r, 0);
        flight_set_b0(r, 0);
        flight_set_turn(r, 0);
    } else {
        flight_set_turn(r, !((long double)lean + G(float, 0x1011312c) >= a) ? 1 : 2);
    }
}

/* 0x10086b71 */
long double __cdecl flight_turn_limit(const uint8_t *r)
{
    return (long double)F(r, 0xe0) + F(r, 0xd4);
}

/* 0x10086b93: +0x4c = the unit vector from the position to the point it heads for */
void __cdecl flight_aim(uint32_t unit)
{
    uint8_t *r = REC(UNIT(unit));
    float from[2] = { F(r, 0x18), F(r, 0x1c) };
    float to[2] = { F(r, 0x2c), F(r, 0x30) };
    vec_direction(from, to, &F(r, 0x4c));
}
