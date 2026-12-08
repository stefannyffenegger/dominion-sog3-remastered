/* The game logic, 0x100d25a3-0x100d2a6f: small unit tests (the rest in that range are not
 * reached by the tests and stay original), and a unit stopping where it is. */
#include "iso_core.h"
#include "patrolblock.h"
#include "soldierway.h"
#include "unitrel.h"

/* 0x100d25a3: whether players `a` and `b` are the same, or, in a network game only,
 * allied (a's alliance bits, +0x1ba0 of the player block, 0x1461 bytes each) */
int32_t __cdecl players_allied(uint32_t a, uint32_t b)
{
    if ((b & 0xffff) == (a & 0xffff))
        return 1;
    if (!I(int32_t, 0x175))
        return 0;
    return (I(uint8_t, 0x1ba0 + (a & 0xffff) * 0x1461) & (1u << (b & 0x1f))) != 0;
}

/* 0x100d2624: whether a unit is a wall post (kinds 0x40-0x4f) */
int32_t __cdecl unit_rec_is_post(const uint8_t *u) { return u && P(int32_t, u, 0xc) >= 0x40 && P(int32_t, u, 0xc) <= 0x4f; }

/* 0x100d26a4: whether unit id `id` (1-1999) is a wall post */
int32_t __cdecl id_is_post(int16_t id) { return id >= 1 && id < 2000 && unit_rec_is_post(IPA(uint8_t *, ISO_UNITS, id)); }

/* 0x100d26fb: whether a unit is a hovercraft: its class (+0x10, the type number times 4) is
 * 0x30-0x37, the Hover Bomber or Hover APC */
int32_t __cdecl ignores_marks(const uint8_t *u)
{
    return u && P(int32_t, u, 0x10) >= 0x30 && P(int32_t, u, 0x10) <= 0x37;
}

/* 0x100d2792: whether a unit is a bridge (type 0x88-0x9c) */
int32_t __cdecl unit_is_bridge(const uint8_t *u) { return u && P(int32_t, u, 0x10) >= 0x88 && P(int32_t, u, 0x10) <= 0x9c; }

/* 0x100d27d8: whether unit id `id` (1-1999) is a bridge */
int32_t __cdecl id_is_bridge(int16_t id) { return id >= 1 && id < 2000 && unit_is_bridge(IPA(uint8_t *, ISO_UNITS, id)); }

/* 0x100d2984: unit `u` stops where it is: its patrol way and hold are cleared, its target
 * point is its place (+0x360/+0x362 0x8300, no legs), and its type's "arrived" handler
 * (0x101545f8) runs with 0xb, or 0x10 when +0x3e bit 18 is set */
void __cdecl unit_idle(uint8_t *u)
{
    P(int16_t, u, 0x70) = P(int16_t, u, 0x52);
    P(int16_t, u, 0x72) = P(int16_t, u, 0x54);
    P(uint16_t, u, 0x1cd) |= 0x10;
    unit_set_hold(u, 0);
    P(uint16_t, u, 0x1e7) = 0;
    P(uint16_t, u, 0x1cd) &= 0xfff7;
    P(uint16_t, u, 0x1cd) &= 0xfffd;
    P(uint16_t, u, 0x360) = 0x8300;
    P(uint16_t, u, 0x362) = 0x8300;
    ai_patrol_clear(u);
    P(uint16_t, u, 0x1cd) &= 0xff7f;
    P(uint16_t, u, 0x1cd) &= 0xfeff;
    typedef void(__cdecl * arrived_fn)(uint32_t, int, int);
    arrived_fn arrived = GP(arrived_fn, 0x101545f8 + P(int32_t, u, 0xc) * 0x44);
    /* the original passes the id with the record pointer's upper half above it */
    arrived(((uint32_t)(uintptr_t)u & 0xffff0000) | P(uint16_t, u, 0x1cb), (P(uint32_t, u, 0x3e) >> 18 & 1) ? 0x10 : 0xb, 0);
}
