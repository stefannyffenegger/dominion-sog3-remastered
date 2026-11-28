/* The game logic, 0x10085e60-0x1008a16c: an aircraft's flight record (0x124 bytes at unit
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
#include "combat.h"
#include "unitorder.h"
#include "shade.h"
#include "spot.h"
#include "prefs.h"
#include "vehcargo.h"
#include "flight.h"

#define home_find ORIG(uint32_t(__cdecl *)(uint32_t, int32_t *, int32_t *, int), 0x1008bd1f)
#define home_assign ORIG(void(__cdecl *)(uint16_t, uint16_t, int), 0x1008c25f)
#define vec_rotate ORIG(void(__cdecl *)(float *, float), 0x1008cb50)
#define crt_sqrt ORIG(long double(__cdecl *)(double), 0x100f4dd0)

#define UNIT(id) (I(uint8_t **, ISO_UNITS)[(id) & 0xffff])
#define REC(u) P(uint8_t *, u, 0x39d)
#define F(r, o) P(float, r, o)
#define N(r, o) P(int32_t, r, o)
#define TENTH 0x3dcccccd

static float fbits(uint32_t b)
{
    union { uint32_t u; float f; } v = { b };
    return v.f;
}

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
    flight_frame_from_type(unit);
}

/* 0x10086265 */
void __cdecl flight_frame_from_type(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    if (u)
        flight_set_frame(unit, P(uint8_t, u, 0x79) * 6);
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

#define flight_set_118 ORIG(void(__cdecl *)(uint8_t *, int32_t), 0x1008717f)
#define flight_set_110 ORIG(void(__cdecl *)(uint8_t *, uint32_t, uint32_t), 0x10087157)
#define flight_net_move ORIG(void(__cdecl *)(uint32_t, int32_t *), 0x100895c2)
#define flight_circle_pad ORIG(void(__cdecl *)(uint32_t), 0x10087a44)
#define home_state ORIG(int32_t(__cdecl *)(uint32_t), 0x1008bfd3)
#define flight_seek_target ORIG(void(__cdecl *)(uint32_t), 0x10088051)
#define home_point ORIG(int32_t(__cdecl *)(uint32_t, int32_t *), 0x1008bf12)
#define flight_turn_space ORIG(long double(__cdecl *)(uint32_t, const int32_t *), 0x10089efb)
#define flight_unload ORIG(void(__cdecl *)(uint32_t, int), 0x100893b6)
#define flight_turn_home ORIG(void(__cdecl *)(uint32_t), 0x10089291)
#define flight_release ORIG(void(__cdecl *)(uint32_t), 0x1008a1e1)
#define cargo_count ORIG(int32_t(__cdecl *)(uint8_t *), 0x100884ed)
#define home_set ORIG(void(__cdecl *)(uint32_t, int, int), 0x1008c129)

static int32_t ftol(long double v) { return (int32_t)(int64_t)v; }

/* the x87 "not equal" test, which a NaN fails */
static int differs(float a, float b) { return a < b || a > b; }

/* due: a tick set at `o` has come (0 < it <= the game tick) */
static int due(const uint8_t *r, int o)
{
    return N(r, o) > 0 && N(r, o) <= I(int32_t, 0x17dd);
}

/* the point it heads for moves on by 0x10113164 along its direction, and the state becomes
 * 6; unit +0x108 is cleared */
static void fly_on(uint8_t *u)
{
    uint8_t *r = REC(u);
    F(r, 0x2c) = (float)((long double)F(r, 0x38) * G(float, 0x10113164) + F(r, 0x2c));
    F(r, 0x30) = (float)((long double)F(r, 0x3c) * G(float, 0x10113164) + F(r, 0x30));
    flight_set_state(r, 6);
    P(int16_t, u, 0x108) = 0;
}

/* 0x10086c07: an aircraft's tick. In network games due moves and targets (+0x110 and
 * +0xfc, by tick +0x118 and +0xf8) are applied first. Flying (+0xc = 1), it steers, climbs,
 * fires and moves on by its speed; otherwise it sinks towards the ground (2, or 10 for
 * +0xc0 = 2 or 3) turning slowly, and lands, or with no pad is destroyed. */
void __cdecl flight_tick(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    uint8_t *r = REC(u);
    if (!r)
        return;
    if (I(int32_t, 0x175) != 0) {
        if (P(uint8_t, u, 0x196) == 0x18) {
            if (due(r, 0x118) && differs(F(r, 0x110), G(float, 0x101130f4)) &&
                differs(F(r, 0x114), G(float, 0x101130f4))) {
                flight_set_118(r, 0);
                flight_copy_108(r, &F(r, 0x110));
                int32_t pt[2] = { ftol(F(r, 0x108)), ftol(F(r, 0x10c)) };
                flight_net_move(unit, pt);
                flight_set_110(r, TENTH, TENTH);
            }
        } else if (due(r, 0xf8) && differs(F(r, 0xfc), G(float, 0x101130f4)) &&
                   differs(F(r, 0x100), G(float, 0x101130f4))) {
            flight_set_f8(r, 0);
            int32_t pt[2] = { ftol(F(r, 0xfc)), ftol(F(r, 0x100)) };
            flight_set_target(unit, pt, N(r, 0x104), 0);
            N(r, 0xfc) = TENTH;
            N(r, 0x100) = TENTH;
        }
    }
    if (N(r, 0x0c) == 1) {
        flight_aim(unit);
        flight_steer(r);
        flight_speed_step(unit);
        flight_approach(unit);
        flight_altitude_step(unit);
        flight_arrive(unit);
        if (N(r, 0x0c) == 1) {
            F(r, 0x18) = (float)(((long double)F(r, 0xdc) + F(r, 0xcc)) * F(r, 0x38) + F(r, 0x18));
            F(r, 0x1c) = (float)(((long double)F(r, 0xdc) + F(r, 0xcc)) * F(r, 0x3c) + F(r, 0x1c));
        }
        flight_update_heading(unit);
        flight_update_cell(u);
        return;
    }
    if (N(r, 0xc4) == 4 && home_state(unit) == 3) {
        int32_t a, b;
        uint16_t pad = (uint16_t)home_find(P(uint8_t, u, 0x14), &a, &b, 1);
        if (!pad) {
            unit_kill(unit & 0xffff, 0x20, 1, 0);
            if (!((P(uint32_t, u, 0x3e) >> 30) & 1)) {
                score_unit_killed(P(uint32_t, u, 0x10), P(uint8_t, u, 0x14), P(uint8_t, u, 0x14));
                P(uint32_t, u, 0x3e) |= 0x40000000;
            }
            return;
        }
        home_assign((uint16_t)unit, pad, 1);
        flight_head_home(unit);
    }
    float floor = N(r, 0xc0) == 2 || N(r, 0xc0) == 3 ? 10.0f : 2.0f;
    if (F(r, 0x20) > floor) {
        F(r, 0x20) = (float)((long double)F(r, 0x20) - (long double)F(r, 0xd8) * 0.25f);
        if (!(F(r, 0x20) >= floor))
            F(r, 0x20) = floor;
        if (N(r, 0xbc) == 1)
            flight_bank_left(r, 3.75f);
        else
            flight_bank_right(r, 3.75f);
        flight_update_heading(unit);
    } else if (N(r, 0xc4) == 4) {
        flight_set_state(r, 9);
        P(uint8_t, u, 0x2d) = 2;
        unit_order(unit, 0, 1, 0);
    } else if (N(r, 0xc4) == 5) {
        flight_set_state(r, 10);
        P(uint8_t, u, 0x2d) = 2;
        unit_order(unit, 0, 1, 0);
    } else if (N(r, 0xc4) == 0xb && due(r, 0xf8)) {
        flight_take_off(unit);
    }
}

/* 0x1008712a */
void __cdecl flight_copy_108(uint8_t *r, const float *v)
{
    N(r, 0x108) = ((const int32_t *)v)[0];
    N(r, 0x10c) = ((const int32_t *)v)[1];
}

/* 0x1008719b, 0x100871c9: the facing vector (+0x40) turns by `a` one way or the other */
void __cdecl flight_bank_left(uint8_t *r, float a)
{
    vec_rotate(&F(r, 0x40), (float)((long double)G(float, 0x10113108) - a));
}
void __cdecl flight_bank_right(uint8_t *r, float a) { vec_rotate(&F(r, 0x40), a); }

/* 0x100871ec: the heading angle (+0x34) from the facing vector, and the sprite frame of the
 * +0x14 frames (+0x10) for it */
void __cdecl flight_update_heading(uint32_t unit)
{
    uint8_t *r = REC(UNIT(unit));
    F(r, 0x34) = (float)vec_angle(&G(float, 0x10149078), &F(r, 0x40));
    N(r, 0x10) = aim_round((float)((long double)N(r, 0x14) * F(r, 0x34) / G(float, 0x10113108)));
    if (N(r, 0x14) <= N(r, 0x10))
        N(r, 0x10) = 0;
}

/* the distance from the position to (x, y), less `off` */
static long double dist_less(const uint8_t *r, float x, float y, float off)
{
    long double dy = (long double)F(r, 0x1c) - y;
    long double dx = (long double)F(r, 0x18) - x;
    return crt_sqrt((double)(dy * dy + dx * dx)) - off;
}

/* 0x10087287: closing in. State 0 (making for +0x108): close enough once within speed^2 /
 * acceleration (+0xb8 = 1). States 4 and 5 (making for the point +0x2c): too close to turn
 * in means flying on past it (states 2 and 3); close enough means arriving, and in state 4
 * choosing a pad. State 6 arrives at once; state 7 looks again for a pad. */
void __cdecl flight_approach(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    uint8_t *r = REC(u);
    if (N(r, 0xb8) == 1) {
        if (N(r, 0xc4) == 4)
            flight_pick_pad(unit);
        return;
    }
    float off = 0.0f;
    if (N(r, 0xc4) == 0)
        off = 128.0f;
    /* the original also works out the time to sink to the ground here and never uses it */
    switch (N(r, 0xc4)) {
    case 0:
        if (flight_facing_target(unit, 30.0f) == 1) {
            long double q = (long double)F(r, 0xcc) / F(r, 0xd0);
            float stop = (float)(q * F(r, 0xcc));
            if (!(dist_less(r, F(r, 0x108), F(r, 0x10c), off) > stop))
                flight_set_b8(r, 1);
        }
        break;
    case 4:
    case 5:
        if (flight_facing_target(unit, 30.0f) == 1) {
            long double q = (long double)F(r, 0xcc) / F(r, 0xd0);
            float qf = (float)q;
            float stop = (float)((long double)F(r, 0xcc) * qf - q * F(r, 0xd0) * qf * G(float, 0x10113110));
            float d = (float)dist_less(r, F(r, 0x2c), F(r, 0x30), off);
            if ((long double)stop * G(float, 0x1011315c) > d) {
                long double t = (long double)G(float, 0x10113108) / flight_turn_limit(r);
                t = t * F(r, 0xcc) / G(float, 0x1011310c) * G(float, 0x10113160);
                float tf = (float)t;
                F(r, 0x2c) = (float)(t * F(r, 0x38) + F(r, 0x2c));
                F(r, 0x30) = (float)((long double)F(r, 0x3c) * tf + F(r, 0x30));
                if (N(r, 0xc4) == 4)
                    flight_set_state(r, 2);
                else if (N(r, 0xc4) == 5)
                    flight_set_state(r, 3);
                int32_t turn = N(r, 0xb4);
                flight_pick_turn(unit);
                if (turn != 0 && N(r, 0xb4) != turn)
                    flight_set_b0(r, 1);
                N(r, 0xc8) = N(r, 0x34);
            } else if (!(d > stop)) {
                flight_set_b8(r, 1);
                if (N(r, 0xc4) == 4)
                    flight_pick_pad(unit);
            }
        }
        break;
    case 6:
        flight_set_b8(r, 1);
        break;
    case 7: {
        uint32_t s = (uint32_t)home_state(unit);
        if (s == 0) {
            flight_head_home(unit);
        } else if (s == 3) {
            int32_t a, b;
            uint16_t pad = (uint16_t)home_find(P(uint8_t, u, 0x14), &a, &b, 1);
            if (pad) {
                home_assign((uint16_t)unit, pad, 1);
                flight_head_home(unit);
            } else {
                fly_on(u);
            }
        }
        break;
    }
    }
}

/* 0x1008782a: 1 when the target vector (+0x4c) lies within `angle` * 0x10113110 of the
 * direction, ahead or behind */
int32_t __cdecl flight_facing_target(uint32_t unit, float angle)
{
    uint8_t *r = REC(UNIT(unit));
    float lim = (float)((long double)angle * G(float, 0x10113110));
    long double v = vec_angle(&F(r, 0x38), &F(r, 0x4c));
    float a = (float)v;
    return !(v >= lim) || !((long double)G(float, 0x10113108) - lim >= a) ? 1 : 0;
}

/* 0x100878b9: arrived, choosing where to come down: home state 0 sets it (6), 1 and 2 circle
 * the pad (0x10087a44), 3 takes a free pad (an id below 2000) or flies on */
void __cdecl flight_pick_pad(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    switch ((uint32_t)home_state(unit)) {
    case 0:
        home_set(unit, 6, 0);
        break;
    case 1:
    case 2:
        flight_circle_pad(unit);
        break;
    case 3: {
        int32_t a, b;
        uint32_t pad = home_find(P(uint8_t, u, 0x14), &a, &b, 1);
        if ((pad & 0xffff) && (pad & 0xffff) < 2000) {
            home_assign((uint16_t)unit, (uint16_t)pad, 1);
            flight_take_off(unit);
        } else {
            fly_on(u);
        }
        break;
    }
    }
}

/* 0x10087c9e: the altitude. Speeding up (+0xb8 = 0) it climbs by its rate up to +0xe8;
 * slowing down (1) it sinks (by 0.75 of the rate, or all of it in state 0) while it stays
 * above 2 (state 0: +0xe4, state 5: 10). In state 0 it looks for its target (0x10088051);
 * in state 5, every 5th tick, a point +0x108 on a blocked cell is moved to a free spot
 * beside it. */
void __cdecl flight_altitude_step(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    uint8_t *r = REC(u);
    if (N(r, 0xb8) == 0) {
        F(r, 0x20) = (float)((long double)F(r, 0xd8) + F(r, 0x20));
        if (!(F(r, 0xe8) >= F(r, 0x20)))
            F(r, 0x20) = F(r, 0xe8);
        if (N(r, 0xc4) == 0)
            flight_seek_target(unit);
        return;
    }
    if (N(r, 0xb8) != 1)
        return;
    float rate = 0.75f, floor = 2.0f;
    if (N(r, 0xc4) == 0) {
        rate = 1.0f;
        floor = F(r, 0xe4);
    } else if (N(r, 0xc4) == 5) {
        floor = 10.0f;
    }
    long double alt = (long double)F(r, 0x20) - (long double)F(r, 0xd8) * rate;
    if (alt >= floor)
        F(r, 0x20) = (float)alt;
    if (N(r, 0xc4) == 0) {
        flight_seek_target(unit);
    } else if (N(r, 0xc4) == 5 && I(uint32_t, 0x17dd) % 5 == 0) {
        int x = ftol(F(r, 0x108)), y = ftol(F(r, 0x10c)), tx, ty;
        int32_t c = IsoVTilePos(g_iso, &x, &y, &tx, &ty);
        if (*(uint8_t *)&I(uint32_t *, 0x1934)[c] & 1) {
            int32_t px = ftol(F(r, 0x108)), py = ftol(F(r, 0x10c)), cell;
            int32_t dir = direction_between((int16_t)px, (int16_t)py, P(int16_t, u, 0x52), P(int16_t, u, 0x54));
            formation_spot(unit, 3, 1, G(uint32_t, 0x10157350 + dir * 4), &px, &py, &cell, 1, 0);
            int32_t pt[2] = { px, py };
            flight_set_target(unit, pt, 2, 0);
            flight_set_108(r, (float)pt[0], (float)pt[1]);
        }
    }
}

/* 0x10088029 */
void __cdecl flight_set_108(uint8_t *r, float x, float y)
{
    F(r, 0x108) = x;
    F(r, 0x10c) = y;
}

/* 0x10088542: the speed change (+0xdc): none at full speed (+0xb8 = 0); slowing down, it
 * grows by the acceleration in state 0, or in states 4 and 5 drops by it, held to the
 * speed less the acceleration below 0 */
void __cdecl flight_speed_step(uint32_t unit)
{
    uint8_t *r = REC(UNIT(unit));
    if (N(r, 0xb8) == 0) {
        N(r, 0xdc) = 0;
    } else if (N(r, 0xb8) == 1) {
        if (N(r, 0xc4) == 0) {
            F(r, 0xdc) = (float)((long double)F(r, 0xd0) + F(r, 0xdc));
        } else if (N(r, 0xc4) == 4 || N(r, 0xc4) == 5) {
            F(r, 0xdc) = (float)((long double)F(r, 0xdc) - F(r, 0xd0));
            if (fabs_x87_wrap(F(r, 0xdc)) > F(r, 0xcc))
                F(r, 0xdc) = (float)-((long double)F(r, 0xcc) - F(r, 0xd0));
        }
    }
}

/* 0x1008865b: taking off for home: flying (+0xc = 1) from rest, it turns for its home
 * point as in `flight_head_home` */
void __cdecl flight_take_off(uint32_t unit)
{
    uint8_t *r = REC(UNIT(unit));
    flight_set_f8(r, 0);
    flight_set_frame(unit, N(r, 0x10));
    int32_t pt[2] = { N(r, 0xf0), N(r, 0xf4) };
    F(r, 0x2c) = (float)pt[0];
    F(r, 0x30) = (float)pt[1];
    N(r, 0x0c) = 1;
    N(r, 0xdc) = 0;
    N(r, 0x54) = 0;
    N(r, 0x58) = 0;
    flight_set_b8(r, 0);
    flight_set_c0(r, 0);
    flight_set_state(r, 4);
    flight_set_bank(r, 0);
    float radius;
    if (flight_circle_check(unit, pt, &radius) == 1) {
        flight_set_turn(r, 0);
        F(r, 0x2c) = (float)((long double)radius * 1.25f * F(r, 0x38) + F(r, 0x2c));
        F(r, 0x30) = (float)((long double)radius * 1.25f * F(r, 0x3c) + F(r, 0x30));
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

/* 0x10088827 */
void __cdecl flight_set_c0(uint8_t *r, int32_t v) { N(r, 0xc0) = v; }

/* 0x10088843: the unit's map cell (+0x56) under its flight position, or 0 off the view */
void __cdecl flight_update_cell(uint8_t *u)
{
    uint8_t *r = REC(u);
    int x = ftol(F(r, 0x18)), y = ftol(F(r, 0x1c)), tx, ty;
    if (map_point_inside(x, y) == 1)
        P(int32_t, u, 0x56) = IsoVTilePos(g_iso, &x, &y, &tx, &ty);
    else
        P(int32_t, u, 0x56) = 0;
}

/* 0x100888c7: 1 when (x, y) plus the view offset (0xd709, 0xd71e) lies inside the map
 * (0xd6f1 by 0xd6f5), its edge excluded */
int32_t __cdecl map_point_inside(int32_t x, int32_t y)
{
    int32_t a = x + I(int32_t, 0xd709), b = y + I(int32_t, 0xd71e);
    return a >= 1 && a < I(int32_t, 0xd6f1) && b >= 1 && b < I(int32_t, 0xd6f5);
}

/* 0x1008893b: steering. Straight ahead or behind (or NaN): no turn (+0xac 2 becomes 3).
 * Within the turn allowance of either: the direction (and, at full speed, the facing)
 * snaps to the target vector. Otherwise it turns by the allowance, rounded to float. */
void __cdecl flight_steer(uint8_t *r)
{
    float lim = (float)flight_turn_limit(r);
    long double v = vec_angle(&F(r, 0x38), &F(r, 0x4c));
    float a = (float)v;
    if (!(v < G(float, 0x101130f0) || v > G(float, 0x101130f0)) ||
        !(a < G(float, 0x10113108) || a > G(float, 0x10113108))) {
        flight_set_ac(r, N(r, 0xac) == 2 ? 3 : 0);
        flight_set_b0(r, 0);
        flight_set_turn(r, 0);
        flight_set_e0(r, 0);
        return;
    }
    if (flight_turn_limit(r) > a || !((long double)G(float, 0x10113108) - flight_turn_limit(r) >= a)) {
        N(r, 0x38) = N(r, 0x4c);
        N(r, 0x3c) = N(r, 0x50);
        if (N(r, 0xb8) == 0) {
            N(r, 0x40) = N(r, 0x4c);
            N(r, 0x44) = N(r, 0x50);
        }
    } else if (N(r, 0xb4) == 1) {
        flight_turn_left(r, lim);
    } else {
        flight_turn_right(r, lim);
    }
    flight_turn_phase(r);
}

/* 0x10088ab7, 0x10088afb: the direction turns by `a` one way or the other, and the facing
 * follows */
void __cdecl flight_turn_left(uint8_t *r, float a)
{
    vec_rotate(&F(r, 0x38), (float)((long double)G(float, 0x10113108) - a));
    N(r, 0x40) = N(r, 0x38);
    N(r, 0x44) = N(r, 0x3c);
}
void __cdecl flight_turn_right(uint8_t *r, float a)
{
    vec_rotate(&F(r, 0x38), a);
    N(r, 0x40) = N(r, 0x38);
    N(r, 0x44) = N(r, 0x3c);
}

/* 0x10088b34: the phase of a turn (+0xac 0-3, thresholds from the table at 0x10149080):
 * by the angle still to turn (to the target angle +0x48) and the angle turned since the
 * last change (+0xc8), both folded to 0-180; each change notes the heading in +0xc8 */
void __cdecl flight_turn_phase(uint8_t *r)
{
    float left, done;
    if (N(r, 0xb4) == 1) {
        left = (float)aim_fabs((float)((long double)F(r, 0x34) - F(r, 0x48)));
        done = (float)aim_fabs((float)((long double)F(r, 0x34) - F(r, 0xc8)));
    } else {
        left = (float)aim_fabs((float)((long double)F(r, 0x48) - F(r, 0x34)));
        done = (float)aim_fabs((float)((long double)F(r, 0xc8) - F(r, 0x34)));
    }
    if (left > G(float, 0x1011312c))
        left = (float)((long double)G(float, 0x10113108) - left);
    if (done > G(float, 0x1011312c))
        done = (float)((long double)G(float, 0x10113108) - done);
    int32_t ph = N(r, 0xac);
    float t = G(float, 0x10149080 + ph * 4), t2 = G(float, 0x10149084 + ph * 4);
    switch (ph) {
    case 0:
        if (!(t > done)) {
            flight_set_ac(r, 1);
            N(r, 0xc8) = N(r, 0x34);
        }
        break;
    case 1:
        if (N(r, 0xb0) == 0) {
            if (!(t > done) && !(t >= left)) {
                flight_set_ac(r, 2);
                N(r, 0xc8) = N(r, 0x34);
            }
        } else if (N(r, 0xb0) == 1 && !(t > done)) {
            flight_set_ac(r, 0);
            flight_set_b0(r, 0);
            N(r, 0xc8) = N(r, 0x34);
        }
        break;
    case 2:
        if (N(r, 0xb0) == 0) {
            if (t2 >= left) {
                flight_set_ac(r, 3);
                N(r, 0xc8) = N(r, 0x34);
            }
        } else if (N(r, 0xb0) == 1 && !(t2 > done)) {
            flight_set_ac(r, 3);
            N(r, 0xc8) = N(r, 0x34);
        }
        break;
    case 3:
        if (N(r, 0xb0) == 1 && !(t > done)) {
            flight_set_ac(r, 0);
            flight_set_b0(r, 0);
            N(r, 0xc8) = N(r, 0x34);
        }
        break;
    }
}

/* 0x10088ebf: arriving. State 6 (flying off) is destroyed once low (0x10113168) or off
 * the map. Otherwise, within a tick's travel of the point it heads for it lands on it and
 * goes on by state; short of it, below 0x1011316c while slowing down, it circles. */
void __cdecl flight_arrive(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    uint8_t *r = REC(u);
    if (N(r, 0xc4) == 6) {
        if (F(r, 0x20) > G(float, 0x10113168) && map_point_inside(ftol(F(r, 0x18)), ftol(F(r, 0x1c))) != 0)
            return;
        unit_kill(unit & 0xffff, 0x20, 1, 0);
        if (!((P(uint32_t, u, 0x3e) >> 30) & 1)) {
            score_unit_killed(P(uint32_t, u, 0x10), P(uint8_t, u, 0x14), P(uint8_t, u, 0x14));
            P(uint32_t, u, 0x3e) |= 0x40000000;
        }
        return;
    }
    long double dx = (long double)F(r, 0x18) - F(r, 0x2c);
    long double dy = (long double)F(r, 0x1c) - F(r, 0x30);
    float d = (float)crt_sqrt((double)(dx * dx + dy * dy));
    if (!((long double)F(r, 0xdc) + F(r, 0xcc) >= d)) {
        if (!(d >= G(float, 0x1011316c)) && N(r, 0xb8) == 1) {
            if (N(r, 0xbc) == 1)
                flight_bank_left(r, 3.75f);
            else
                flight_bank_right(r, 3.75f);
        }
        return;
    }
    N(r, 0x18) = N(r, 0x2c);
    N(r, 0x1c) = N(r, 0x30);
    uint8_t *target = UNIT(P(uint16_t, u, 0x17d));
    switch (N(r, 0xc4)) {
    case 0:
        if (P(uint16_t, u, 0x17d) == 0)
            flight_release(unit);
        break;
    case 1:
        iso_debug_print();
        if (target && cargo_count(u) > 0)
            flight_unload(unit, 1);
        else
            flight_head_home(unit);
        break;
    case 2:
        flight_head_home(unit);
        break;
    case 3: {
        int32_t pt[2] = { ftol(F(r, 0x24)), ftol(F(r, 0x28)) };
        flight_set_target(unit, pt, N(r, 0xc0), 0);
        break;
    }
    case 4:
    case 5:
        N(r, 0x0c) = 0;
        flight_set_108(r, fbits(TENTH), fbits(TENTH));
        break;
    case 8:
        F(r, 0x2c) = (float)N(r, 0xf0);
        F(r, 0x30) = (float)N(r, 0xf4);
        flight_set_state(r, 7);
        flight_set_b8(r, 0);
        flight_turn_home(unit);
        break;
    }
}

/* 0x1008981d: sends the aircraft to `pt` (unless already within 32 of the point it heads
 * for, or a target is pending). Before tick `when` it is kept pending (+0xfc, +0xf8).
 * Otherwise it flies (+0xc = 1) with +0xc0 = `how`: from rest it first takes its heading
 * from its frame and, in state 4, its home (or a pad). A carrier (type +0xe0) makes for the
 * middle of the cell (state 5, +0xc0 2; `pt` is changed). If the point is inside its
 * turning circle it flies on past it by 1.5 radii, or in network games with `how` 1 widens
 * its turn (0x10089efb). 1 when sent. */
int32_t __cdecl flight_set_target(uint32_t unit, int32_t *pt, int32_t how, int32_t when)
{
    uint8_t *u = UNIT(unit);
    uint8_t *r = REC(u);
    if (!r || N(r, 0xf8) != 0)
        return 0;
    int32_t ax = pt[0] - ftol(F(r, 0x2c));
    if ((ax < 0 ? -ax : ax) < 0x20) {
        int32_t ay = pt[1] - ftol(F(r, 0x30));
        if ((ay < 0 ? -ay : ay) < 0x20)
            return 0;
    }
    if (I(int32_t, 0x17dd) < when) {
        flight_set_f8(r, when);
        F(r, 0xfc) = (float)pt[0];
        F(r, 0x100) = (float)pt[1];
        N(r, 0x104) = how;
        return 1;
    }
    flight_set_f8(r, 0);
    if (N(r, 0x0c) == 0)
        flight_set_frame(unit, N(r, 0x10));
    if (N(r, 0x0c) == 0 && N(r, 0xc4) == 4) {
        int32_t home[2];
        if (home_point(unit, home) == 1) {
            N(r, 0xf0) = home[0];
            N(r, 0xf4) = home[1] - ftol(F(r, 0xec));
            home_set(unit, 7, 0);
        } else {
            int32_t a, b;
            uint16_t pad = (uint16_t)home_find(P(uint8_t, u, 0x14), &a, &b, 1);
            if (pad) {
                home_assign((uint16_t)unit, pad, 1);
                flight_head_home(unit);
            } else {
                fly_on(u);
            }
        }
    }
    F(r, 0x2c) = (float)pt[0];
    F(r, 0x30) = (float)pt[1];
    N(r, 0x0c) = 1;
    N(r, 0xdc) = 0;
    N(r, 0x54) = 0;
    N(r, 0x58) = 0;
    N(r, 0x38) = N(r, 0x40);
    N(r, 0x3c) = N(r, 0x44);
    flight_set_b8(r, 0);
    flight_set_c0(r, how);
    flight_set_bank(r, 0);
    flight_set_e0(r, 0);
    if (N(r, 0xc0) == 0)
        flight_set_state(r, 2);
    if (flight_carries(unit) == 1) {
        int x = pt[0], y = pt[1], sx, sy;
        IsoVTilePos(g_iso, &x, &y, &sx, &sy);
        pt[0] = sx + 0x20;
        pt[1] = sy + 0x10;
        flight_set_2c(r, (float)pt[0], (float)pt[1]);
        flight_set_24(r, (float)pt[0], (float)pt[1]);
        flight_copy_108(r, &F(r, 0x2c));
        flight_set_c0(r, 2);
        flight_set_state(r, 5);
    } else if (P(uint16_t, u, 0x17d) == 0 && how != 1) {
        flight_set_108(r, fbits(TENTH), fbits(TENTH));
    }
    float radius;
    if (flight_circle_check(unit, pt, &radius) == 1) {
        if (I(int32_t, 0x175) == 0 || N(r, 0xc0) != 1) {
            flight_set_turn(r, 0);
            F(r, 0x2c) = (float)((long double)1.5f * radius * F(r, 0x38) + F(r, 0x2c));
            F(r, 0x30) = (float)((long double)1.5f * radius * F(r, 0x3c) + F(r, 0x30));
            if (N(r, 0xc0) == 0 || N(r, 0xc0) == 2 || N(r, 0xc0) == 3)
                flight_set_state(r, 3);
            else if (N(r, 0xc0) == 1)
                flight_set_state(r, 1);
            flight_pick_turn(unit);
            return 1;
        }
        float e0 = (float)flight_turn_space(unit, pt);
        F(r, 0xe0) = e0;
        iso_debug_print();
    }
    int32_t turn = N(r, 0xb4);
    flight_pick_turn(unit);
    if (turn != 0 && N(r, 0xb4) != turn)
        flight_set_b0(r, 1);
    N(r, 0xc8) = N(r, 0x34);
    return 1;
}

/* 0x10089e61: 1 when the unit's type carries others (+0xe0) */
int32_t __cdecl flight_carries(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    return u && P(int32_t, P(uint8_t *, u, 0x32), 0xe0) >= 1;
}

/* 0x10089eb7, 0x10089ed9 */
void __cdecl flight_set_24(uint8_t *r, float x, float y)
{
    F(r, 0x24) = x;
    F(r, 0x28) = y;
}
void __cdecl flight_set_2c(uint8_t *r, float x, float y)
{
    F(r, 0x2c) = x;
    F(r, 0x30) = y;
}

/* 0x1008a000: an order to fly to `pt`; a carrier first calls its queued passengers, and
 * not at all when none comes */
int32_t __cdecl flight_order(uint32_t unit, int32_t *pt, int32_t how, int32_t when)
{
    uint8_t *r = REC(UNIT(unit));
    if (!r)
        return 0;
    if (flight_carries(unit) == 1 && cargo_queue_call(unit) == 0)
        return 0;
    flight_set_24(r, (float)pt[0], (float)pt[1]);
    return flight_set_target(unit, pt, how, when);
}

/* 0x1008a0c1: the sprite frame (+0x10) and the heading from it: the angle frame *
 * 0x10113174, the direction (1, 0) turned by it, the facing the same */
void __cdecl flight_set_frame(uint32_t unit, int32_t frame)
{
    uint8_t *r = REC(UNIT(unit));
    if (!r)
        return;
    N(r, 0x10) = frame;
    float a = (float)((long double)frame * G(float, 0x10113174));
    F(r, 0x34) = a;
    N(r, 0x38) = G(int32_t, 0x10149078);
    N(r, 0x3c) = G(int32_t, 0x1014907c);
    vec_rotate(&F(r, 0x38), a);
    N(r, 0x40) = N(r, 0x38);
    N(r, 0x44) = N(r, 0x3c);
}
