/* The game logic, 0x1008a28b-0x1008c4d9: an aircraft unit once per tick (its action, then its
 * flight record moving it), its AI state (dropping off and picking up cargo), its two
 * sprites (the aircraft at its altitude and its shadow on the ground) and the hover pads
 * (unit types 0x60-0x63) it lands on. */
#include "iso_core.h"
#include "effecthit.h"
#include "unitdelete.h"
#include "unitorder.h"
#include "playerinfo.h"
#include "sound.h"
#include "intfwave.h"
#include "aim.h"
#include "unit.h"
#include "sector.h"
#include "healthbar.h"
#include "netsellin.h"
#include "weapons.h"
#include "vehcargo.h"
#include "buildinfo.h"
#include "flight.h"
#include "netflags.h"
#include "netcargo.h"
#include "aibuild.h"
#include "aircraft.h"

/* not rewritten yet (names ours, provisional) */
#define unit_set_action ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int), 0x1009cf5b)
#define crt_sqrt ORIG(long double(__cdecl *)(double), 0x100f4dd0)

#define UNITS I(uint8_t **, ISO_UNITS)
#define UNIT(id) (UNITS[(id) & 0xffff])
#define REC(u) P(uint8_t *, u, 0x39d)
#define HSL I(void *, ISO_HSL)
#define TICK I(uint32_t, 0x17dd)
#define U_FLAGS2 0x10e
#define U_FRAME 0x145 /* short: the sprite cell */

static int32_t ftol(long double v) { return (int32_t)(int64_t)v; }

/* 0x1008a28b: an aircraft's tick. A unit marked for removal (or asked to, action 'L') is
 * deleted. Otherwise the action asked for starts (0x26: the take-off, counted down over
 * six frames from table 0x10149066), then the flight record moves it: its frame, map
 * position and facing follow, it enters the sector grid, its type's handler runs, and on a
 * pad (state 9) it is repaired by one point every 24 ticks while the pad stands. */
void __cdecl aircraft_tick(uint32_t id)
{
    uint8_t *u = UNIT(id);
    if ((P(uint32_t, u, U_FLAGS) >> 0x16 & 1) || P(uint8_t, u, 0x148) == 'L') {
        IsoDeleteUnitC(g_iso, id & 0xffff, ~(P(uint32_t, u, U_FLAGS) >> 0x11) & 1);
        return;
    }
    if (P(int16_t, u, 0x1c9) >= 0) {
        if (P(int16_t, u, 0x1c9) == 0)
            unit_emp_recover(id);
        else
            P(int16_t, u, 0x1c9)--;
    }
    if (P(uint32_t, u, 0x149)) {
        if (TICK < P(uint32_t, u, 0x149))
            return;
        P(uint32_t, u, 0x149) = 0;
    }
    P(uint8_t, u, 0x147) = P(uint8_t, u, 0x148);
    switch (P(uint8_t, u, 0x147)) {
    case 0:
        unit_set_flag_2a(u, 0);
        unit_order(id, 0, 1, 0);
        if (P(uint8_t, u, U_SEL_STATE) == 4)
            P(uint8_t, u, U_SEL_STATE) = 2;
        if (P(uint8_t, u, 0x156) > 1)
            P(uint8_t, u, U_SEL_STATE) = 4;
        break;
    case 1:
    case 2:
        unit_set_flag_2a(u, 1);
        unit_order(id, 6, 1, 0);
        break;
    case 5:
        unit_order(id, 6, 1, 0);
        break;
    case 6:
        unit_order(id, 5, 1, 0);
        break;
    case 0x20:
    case 0x21:
        P(uint32_t, u, U_FLAGS) |= 0x400000;
        unit_order(id, 0x4c, 1, 0);
        if (!(P(uint32_t, u, U_FLAGS) >> 0x11 & 1))
            player_announce(P(uint8_t, u, U_PLAYER), 0x2c, 1);
        break;
    case 0x26:
        if (!(P(uint32_t, u, U_FLAGS2) >> 0x1f & 1)) {
            P(uint32_t, u, U_FLAGS2) |= 0x80000000;
            P(uint8_t, u, 0x157) = 6;
            if (I(int32_t, 0x17f5) == 4)
                unit_voice(u, 7, 0, 0);
        }
        if (!P(uint8_t, u, 0x157)) {
            flight_take_off(id);
            P(uint32_t, u, U_FLAGS2) &= 0x7fffffff;
            unit_order(id, 2, 1, 0);
        } else {
            P(uint16_t, u, U_FRAME) = ((const uint16_t *)ORIG_PTR(0x10149066))[P(uint8_t, u, 0x157)];
            P(uint32_t, u, U_FLAGS2) &= 0xffff7fff;
            P(uint8_t, u, 0x157)--;
        }
        break;
    case 0x46:
        unit_order(id, 0x47, 1, 0);
        break;
    case 0x47:
        unit_set_flag_2a(u, 0);
        unit_order(id, 0x47, 1, 0);
        if (P(uint8_t, u, U_SEL_STATE) > 1)
            P(uint8_t, u, U_SEL_STATE) = 2;
        break;
    case 0x48:
        unit_order(id, 0, 1, 0);
        break;
    }
    if (P(uint8_t, u, 0x147))
        P(uint8_t, u, U_SEL_STATE) = 4;
    if (!REC(u))
        return;
    flight_tick(id);
    uint8_t *r = REC(u);
    if (P(uint8_t, u, 0x147) != 0x26)
        P(int16_t, u, U_FRAME) = (int16_t)aircraft_frame(id);
    P(int16_t, u, U_X) = (int16_t)ftol(P(float, r, 0x18));
    P(int16_t, u, U_Y) = (int16_t)ftol(P(float, r, 0x1c));
    P(uint8_t, u, 0x79) = (uint8_t)aim_round((float)((long double)P(int32_t, r, 0x10) / G(float, 0x10113178)));
    if ((P(int32_t, r, 0xc) || P(int16_t, u, 0x1a1) == -1) && !(P(uint32_t, u, U_FLAGS2) >> 0xf & 1) &&
        map_point_inside(P(int16_t, u, U_X), P(int16_t, u, U_Y)) == 1)
        unit_sector_update(id, 1, 1);
    typedef void(__cdecl * TypeHandler)(uint32_t, int);
    TypeHandler h = G(TypeHandler, 0x101545ec + P(int32_t, u, U_ID_TYPE) * 0x44);
    if (h && !(P(uint32_t, u, U_FLAGS2) >> 0xf & 1))
        h(id, 1);
    int16_t full = (int16_t)unit_max_health(u, 0);
    if (P(int32_t, r, 0xc4) == 9 && P(uint16_t, u, 0x108) && P(int16_t, u, 0xd6) < full) {
        uint8_t *pad = UNITS[P(uint16_t, u, 0x108)];
        if (pad && P(uint8_t, pad, 0x30) > 1) {
            if (!P(uint32_t, u, 0xa4)) {
                P(uint32_t, u, 0xa4) = TICK + 0x18;
            } else if (TICK > P(uint32_t, u, 0xa4)) {
                P(int16_t, u, 0xd6)++;
                unit_health_bar(id, 0);
                if (I(int32_t, 0x175) && unit_is_local_u(u))
                    net_send_unit_state((uint16_t)id);
                if (P(int16_t, u, 0xd6) == full)
                    P(uint32_t, u, 0xa4) = 0;
            }
        }
    } else {
        P(uint32_t, u, 0xa4) = 0;
    }
}

/* 0x1008a937: the sprite cell from the record's frame (+0x10, five cells each): one or two
 * on for a bank in the turn's direction (+0xb0, +0xb4), three or four against it, by the
 * turn phase (+0xac: 1 and 3 half, 2 full) */
int32_t __cdecl aircraft_frame(uint32_t id)
{
    uint8_t *r = REC(UNIT(id));
    int32_t f = P(int32_t, r, 0x10) * 5;
    int32_t phase = P(int32_t, r, 0xac), turn = P(int32_t, r, 0xb4);
    int32_t add = (phase == 1 || phase == 3) ? 1 : phase == 2 ? 2 : 0;
    int32_t same = P(int32_t, r, 0xb0) == 0 ? 1 : P(int32_t, r, 0xb0) == 1 ? 2 : 0;
    if (same && add) {
        if (turn == same)
            f += add;
        else if (turn == 3 - same)
            f += add + 2;
    }
    return f;
}

/* 0x1008aaf6: an aircraft's AI state (+0x196 from +0x197, after the wait at +0x199): 0xb,
 * 0x18 and 0x1e stay with the unit it carries for (+0x17d) while that can be attacked,
 * else it is let go; 0x38-0x3b pick up cargo (0x39 flies to it, 0x38 calls it, 0x3a waits
 * until it is full or none is left) and drop it (0x3b) */
void __cdecl aircraft_ai(uint32_t id)
{
    uint8_t *u = UNIT(id);
    if (!u)
        return;
    if (P(uint32_t, u, 0x199)) {
        if (TICK < P(uint32_t, u, 0x199))
            return;
        P(uint32_t, u, 0x199) = 0;
    }
    uint32_t other = P(uint16_t, u, 0x17d);
    uint8_t *o = UNITS[other];
    int32_t ok = unit_can_attack(id, other, 0, 1);
    P(uint8_t, u, 0x196) = P(uint8_t, u, 0x197);
    uint8_t *r;
    switch (P(uint8_t, u, 0x196)) {
    case 0x0b:
        if (o && ok) {
            P(uint32_t, u, U_FLAGS2) |= 1;
            flight_unload(id, 0);
            unit_set_action(id, 0x18, 0, 0);
        } else {
            flight_release(id);
        }
        break;
    case 0x18:
        if (o && ok)
            unit_set_action(id, 0x18, 0, 0);
        else
            flight_release(id);
        break;
    case 0x1e:
        if (o && ok)
            unit_set_action(id, 0x18, 0, 0);
        else if (P(uint8_t, u, U_FLAGS2) & 1)
            flight_release(id);
        break;
    case 0x38:
        unit_set_action(id, cargo_queue_go(id) ? 0x3a : 0x1e, 1, 0);
        break;
    case 0x39:
        if (!P(uint16_t, u, 0xfa))
            unit_set_action(id, 0x1e, 1, 0);
        r = REC(u);
        if (P(int32_t, r, 0xc4) == 9) {
            if (!aircraft_to_cargo(id))
                unit_set_action(id, 0x1e, 1, 0);
        } else if (P(int32_t, r, 0xc4) == 10) {
            if (!aircraft_cargo_close(id)) {
                if (!aircraft_to_cargo(id))
                    unit_set_action(id, 0x1e, 1, 0);
            } else if (!P(uint8_t, u, 0x147) && !P(uint8_t, u, 0x148)) {
                unit_order(id, 0x47, 1, 0);
            } else if (P(uint8_t, u, 0x147) == 0x47 && P(uint8_t, u, 0x148) == 0x47) {
                unit_set_action(id, 0x38, 1, 0);
            }
        }
        break;
    case 0x3a:
        if (P(int32_t, P(uint8_t *, u, 0x32), 0xe0) <= (int32_t)P(uint8_t, u, 0xf3) || !P(uint16_t, u, 0xfa)) {
            unit_order(id, 0x48, 1, 0);
            unit_set_action(id, 0x1e, 1, 0);
            P(uint8_t, u, U_SEL_STATE) = 4;
        }
        break;
    case 0x3b:
        if (!P(uint16_t, u, 0xf6))
            unit_set_action(id, 0x1e, 1, 0);
        r = REC(u);
        if (P(int32_t, r, 0xc4) == 9) {
            if (!aircraft_to_drop(id))
                unit_set_action(id, 0x1e, 1, 0);
        } else if (P(int32_t, r, 0xc4) == 10) {
            cargo_all_action(id);
            unit_set_action(id, 0x1e, 1, 0);
            P(uint8_t, u, U_SEL_STATE) = 4;
            if (P(uint32_t, u, U_FLAGS) >> 0x1c & 1)
                aircraft_wait(id);
        }
        break;
    default:
        DebugStr((const char *)ORIG_PTR(0x1014930c), P(uint8_t, u, 0x196));
        unit_set_action(id, 0x1e, 1, 0);
        break;
    }
}

/* 0x1008b390: the middle of the units waiting to board (the chain at +0xfa, below 2000;
 * types 0x30-0x37 left out); the count, 0 for a type that carries none */
int32_t __cdecl aircraft_cargo_centre(uint32_t id, int32_t *x, int32_t *y)
{
    uint8_t *u = UNIT(id);
    if (!u || !P(int32_t, P(uint8_t *, u, 0x32), 0xe0))
        return 0;
    int32_t sx = 0, sy = 0, n = 0;
    uint16_t c = P(uint16_t, u, 0xfa);
    while (c && c < 2000 && UNITS[c]) {
        uint8_t *p = UNITS[c];
        if (p && (P(int32_t, p, U_ID_TYPE) < 0x30 || P(int32_t, p, U_ID_TYPE) > 0x37)) {
            sx += P(int16_t, p, U_X);
            sy += P(int16_t, p, U_Y);
            n++;
        }
        c = P(uint16_t, p, 0xfa);
    }
    *x = n ? sx / n : 0;
    *y = n ? sy / n : 0;
    return n;
}

/* 0x1008b61a: whether those units are nearer than 0x1011317c (or there are none) */
int32_t __cdecl aircraft_cargo_close(uint32_t id)
{
    uint8_t *u = UNIT(id);
    int32_t x, y;
    if (!aircraft_cargo_centre(id, &x, &y))
        return 1;
    uint32_t dx = (uint32_t)(x - P(int16_t, u, U_X)), dy = (uint32_t)(y - P(int16_t, u, U_Y));
    long double d = crt_sqrt((double)(int32_t)(dx * dx + dy * dy));
    return !(d >= G(float, 0x1011317c));
}

/* 0x1008b6de: the aircraft's sprites follow it: the aircraft drawn its altitude higher
 * (depth y + altitude + 10055), the shadow on the ground (y + 10050); mirrored for cells
 * that table 0x10149090 maps; the shadow carries the selection marker */
void __cdecl aircraft_sprite_update(uint32_t id)
{
    uint8_t *u = UNIT(id);
    if (P(uint8_t, u, U_SEL_STATE) == 1) {
        if (P(int32_t, REC(u), 0xc4) == 9 || P(int32_t, REC(u), 0xc4) == 10)
            return;
        P(uint8_t, u, U_SEL_STATE) = 4;
    }
    void *s = P(void *, u, 4);
    int32_t level = (int16_t)ftol(P(float, REC(u), 0x20)) + P(int16_t, u, U_Y) + 0x2747;
    int32_t shadow = P(int16_t, u, U_Y) + 0x2742;
    if (P(int32_t, REC(u), 8) != shadow && (P(uint32_t, u, U_FLAGS) >> 3 & 1)) {
        P(int32_t, REC(u), 8) = shadow;
        SpriteSetLevel(HSL, P(void *, REC(u), 4), shadow);
    }
    if (P(int16_t, u, 0x66) != level && (P(uint32_t, u, U_FLAGS) >> 3 & 1)) {
        P(int16_t, u, 0x66) = (int16_t)level;
        SpriteSetLevel(HSL, s, level);
    }
    SpriteSetRedraw(HSL, s, 0, 0);
    SpriteSetRedraw(HSL, P(void *, REC(u), 4), 0, 0);
    int32_t cell = P(uint16_t, u, U_FRAME);
    int16_t mirror = ((const int16_t *)ORIG_PTR(0x10149090))[cell];
    if (mirror < 0) {
        if (P(uint8_t, u, 0x159))
            P(uint32_t, u, U_FLAGS2) |= 0x100;
        P(uint8_t, u, 0x159) = 0;
    } else {
        cell = mirror;
        if (!P(uint8_t, u, 0x159))
            P(uint32_t, u, U_FLAGS2) |= 0x100;
        P(uint8_t, u, 0x159) = 1;
    }
    if (P(uint32_t, u, U_FLAGS2) >> 8 & 1) {
        int flip = P(uint8_t, u, 0x159) == 1;
        SpriteSetFlip(HSL, s, flip, 0);
        SpriteSetFlip(HSL, P(void *, REC(u), 4), flip, 0);
        P(uint32_t, u, U_FLAGS2) &= 0xfffffeff;
    }
    SpriteReplaceCellRange(HSL, P(void *, u, 8), P(void *, REC(u), 4),
                           P(int32_t, P(uint8_t *, u, 0x32), 0x7c) * 8 + cell, 0, 1);
    SpriteReplaceCellRange(HSL, P(void *, u, 8), s, cell, 0, 1);
    SpriteSetPosition(HSL, P(void *, REC(u), 4), P(int16_t, u, U_X), P(int16_t, u, U_Y), 0);
    SpriteSetPosition(HSL, s, P(int16_t, u, U_X), P(int16_t, u, U_Y) - (int16_t)ftol(P(float, REC(u), 0x20)), 0);
    if (!P(uint8_t, u, U_SELECTED)) {
        G(uint32_t, 0x1015728c) = 0;
        G(uint32_t, 0x10157290) = 0xffffffff;
        G(uint32_t, 0x10157294) = 0xffffffff;
    } else {
        uint32_t not_ours = P(uint8_t, u, U_PLAYER) != I(uint32_t, ISO_LOCAL_PLAYER);
        G(uint32_t, 0x1015728c) = (I(int32_t, 0x175) ? 2u : 0u) + not_ours + 1;
        G(uint32_t, 0x10157290) = 0;
        G(int32_t, 0x10157294) = P(int16_t, u, 0x8c + P(uint8_t, u, 0x159) * 2);
    }
    G(uint32_t, 0x10157298) = (I(uint8_t, 0xeea) & 8) ? 0xb : 0xffffffff;
    SpriteSendMessage(HSL, P(void *, REC(u), 4), 7, ORIG_PTR(0x10157288));
    G(uint32_t, 0x1015728c) = 0;
    G(uint32_t, 0x10157290) = 0xffffffff;
    G(uint32_t, 0x10157294) = 0xffffffff;
    G(uint32_t, 0x10157298) = 0xffffffff;
    SpriteSendMessage(HSL, s, 7, ORIG_PTR(0x10157288));
    if (P(uint8_t, u, U_SEL_STATE) == 2 && TICK > 2)
        P(uint8_t, u, U_SEL_STATE) = 1;
}

/* whether unit p is a hover pad (types 0x60-0x63) */
static int is_pad(const uint8_t *p) { return p && P(int32_t, p, U_ID_TYPE) >= 0x60 && P(int32_t, p, U_ID_TYPE) <= 0x63; }

/* whether player `who` counts `p`'s owner as an ally (the alliance bits at +0x1ba0) */
static int allied_to(uint32_t who, const uint8_t *p)
{
    return (1u << (P(uint8_t, p, U_PLAYER) & 0x1f)) & I(uint8_t, who * 0x1461 + 0x1ba0);
}

/* IsoHoverPadAvailable (0x1008bc09): the local player's free hover pads (none landed, +0x108) */
int __stdcall IsoHoverPadAvailable(uint8_t *iso)
{
    (void)iso;
    int n = 0;
    for (int i = 0; i < I(int32_t, 0x1b43); i++) {
        uint8_t *p = UNITS[I(int32_t *, 0xd67a)[i]];
        if (is_pad(p) && P(uint8_t, p, U_PLAYER) == I(uint32_t, ISO_LOCAL_PLAYER) &&
            allied_to(I(uint32_t, ISO_LOCAL_PLAYER), p) && !P(uint16_t, p, 0x108))
            n++;
    }
    /* the original's debug print of the count (switched off) is left out */
    return n;
}

/* 0x1008bd1f: a free hover pad of the player (its id, the position in x, y), or with `allied`
 * the first free one of an ally; 0: none */
uint16_t __cdecl pad_find(uint32_t player, int32_t *x, int32_t *y, int32_t allied)
{
    int found = 0;
    uint16_t alt = 0;
    for (int i = 0; i < I(int32_t, 0x1b43); i++) {
        uint32_t id = I(uint32_t *, 0xd67a)[i];
        uint8_t *p = UNITS[id];
        if (!is_pad(p))
            continue;
        if (P(uint8_t, p, U_PLAYER) == player) {
            if (!P(uint16_t, p, 0x108)) {
                *x = P(int16_t, p, U_X);
                *y = P(int16_t, p, U_Y);
                return (uint16_t)id;
            }
        } else if (allied && !found && allied_to(player, p) && !P(uint16_t, p, 0x108)) {
            alt = (uint16_t)id;
            found = 1;
        }
    }
    if (allied && found && UNITS[alt] && !P(uint16_t, UNITS[alt], 0x108)) {
        *x = P(int16_t, UNITS[alt], U_X);
        *y = P(int16_t, UNITS[alt], U_Y);
        return alt;
    }
    return 0;
}

/* 0x1008bfd3: the state of the pad the aircraft is paired with (+0x108 both ways), by the
 * pad's action: 0 (1) open, 1 (2, 3) moving, 2 (0) idle, 3 gone, unpaired or being destroyed
 * (0x14, 0x16, 0x20, 0x21, 0x4c, 0x4f), 0xff otherwise */
int32_t __cdecl pad_state(uint32_t unit)
{
    uint8_t *u = UNIT(unit);
    uint8_t *p = UNITS[P(uint16_t, u, 0x108)];
    if (!u || !p || P(uint16_t, p, 0x108) != (unit & 0xffff))
        return 3;
    switch (P(uint8_t, p, 0x147)) {
    case 0:
        return 2;
    case 1:
        return 0;
    case 2:
    case 3:
        return 1;
    case 0x14:
    case 0x16:
    case 0x20:
    case 0x21:
    case 0x4c:
    case 0x4f:
        return 3;
    default:
        return 0xff;
    }
}

/* 0x1008c129: asks the pad (`pad`, or with 0 the aircraft's own while its state is 0) to open
 * (6: door state 4, unless open at 8) or close (7: 5, unless shut at 9); the door state, the
 * pad's state when that is not 0, or 0xfe for another request */
uint32_t __cdecl pad_door(uint32_t unit, int32_t request, uint32_t pad)
{
    uint8_t *p;
    if (!(pad & 0xffff)) {
        p = UNITS[P(uint16_t, UNIT(unit), 0x108)];
        int32_t s = pad_state(unit);
        if (s)
            return (uint32_t)s;
    } else {
        p = UNIT(pad);
    }
    if (request == 6) {
        if (P(uint8_t, p, 0x107) != 8)
            P(uint8_t, p, 0x107) = 4;
    } else if (request == 7) {
        if (P(uint8_t, p, 0x107) != 9)
            P(uint8_t, p, 0x107) = 5;
    } else {
        return 0xfe;
    }
    return P(uint8_t, p, 0x107);
}

/* 0x1008c25f: pairs the aircraft with the pad; its home point becomes the pad's position,
 * raised by the pad type's height (+200, kept as a float at +0xec); with `update` the pad
 * owner's build buttons are refreshed */
void __cdecl pad_link(uint32_t unit, uint32_t pad, int32_t update)
{
    uint8_t *u = UNIT(unit);
    uint8_t *r = REC(u);
    uint8_t *p = UNIT(pad);
    P(uint16_t, u, 0x108) = (uint16_t)pad;
    P(uint16_t, p, 0x108) = (uint16_t)unit;
    P(float, r, 0xec) = (float)P(int32_t, P(uint8_t *, p, 0x32), 200);
    P(int32_t, r, 0xf0) = P(int16_t, p, U_X);
    P(int32_t, r, 0xf4) = P(int16_t, p, U_Y) - ftol(P(float, r, 0xec));
    if (update && I(int32_t, 0x154))
        IsoUpdateIntfOptionsC(g_iso, P(uint8_t, p, U_PLAYER));
}

/* 0x1008c3b1: a pad's door moves one step (+0x106, 0-14) while opening (4, then open: 8) or
 * closing (5, then shut: 9); the sprite cells to add (step + 5), 0 for a unit not a pad */
int32_t __cdecl pad_door_step(uint32_t id)
{
    uint8_t *p = UNIT(id);
    if (!is_pad(p))
        return 0;
    switch (P(uint8_t, p, 0x107)) {
    case 4:
        if (P(int8_t, p, 0x106) < 14)
            P(int8_t, p, 0x106)++;
        else
            P(uint8_t, p, 0x107) = 8;
        break;
    case 5:
        if (P(int8_t, p, 0x106) > 0)
            P(int8_t, p, 0x106)--;
        else
            P(uint8_t, p, 0x107) = 9;
        break;
    }
    return P(int8_t, p, 0x106) + 5;
}

/* 0x1008b018: the aircraft waits (state 0xb) until three network delays from now (+0xf8).
 * Not reached by a test. */
void __cdecl aircraft_wait(uint32_t unit)
{
    uint8_t *r = P(uint8_t *, I(uint8_t **, ISO_UNITS)[unit & 0xffff], 0x39d);
    flight_set_state(r, 0xb);
    uint32_t per = 1000 / I(uint32_t, 0xd863);
    flight_set_f8(r, I(int32_t, 0x17dd) + ((int32_t)per + net_delay()) * 3);
}

/* 0x1008b26e: the nearest cell to (x, y) neither blocked (bit 0) nor taken by a unit, along
 * the search rings from `ring` to 11: the point moved by its offset, 1; else 0. Not
 * reached by a test. */
int32_t __cdecl free_cell_near(int32_t *x, uint32_t *y, int32_t ring)
{
    int tx = *x, ty = (int)*y, a, b;
    int32_t c = IsoVTilePos(g_iso, &tx, &ty, &a, &b);
    for (; ring < 0xc; ring++) {
        uint8_t *rg = ring_entry(ring);
        for (int32_t i = 0; i < P(int32_t, rg, 4); i++) {
            uint8_t *pt = P(uint8_t *, rg, 8) + i * 8;
            uint32_t f = I(uint32_t *, 0x1934)[P(int32_t, pt, 0) + c];
            if (!(f & 1) && !(f >> 16 & 0xfff)) {
                *x += P(int16_t, pt, 4);
                *y += (uint32_t)(int32_t)P(int16_t, pt, 6);
                return 1;
            }
        }
    }
    return 0;
}

/* 0x1008b0a2: a local aircraft flies to drop its cargo: at the centre of its cargo's
 * targets (`aircraft_cargo_centre`), moved to a free cell when that one is blocked (or,
 * with none, to the local player's first selected unit), noted in +0x24 and flown to
 * (mode 2) from the clock plus the network delay, sent to the others in a network game.
 * 1 when sent. Not reached by a test. */
int32_t __cdecl aircraft_to_cargo(uint32_t unit)
{
    if (unit_is_local(unit) != 1)
        return 0;
    uint8_t *u = I(uint8_t **, ISO_UNITS)[unit & 0xffff];
    int32_t x;
    uint32_t y;
    if (!aircraft_cargo_centre(unit, &x, (int32_t *)&y))
        return 0;
    int tx = x, ty = (int)y, a, b;
    uint32_t f = I(uint32_t *, 0x1934)[IsoVTilePos(g_iso, &tx, &ty, &a, &b)];
    if (((f & 1) || (f >> 16 & 0xfff)) && !free_cell_near(&x, &y, 1)) {
        uint8_t *s = I(uint8_t **, ISO_UNITS)[*I(int16_t *, 0x193c + I(int32_t, 0x1b65) * 4)];
        x = P(int16_t, s, 0x52);
        y = (uint32_t)(int32_t)P(int16_t, s, 0x54);
    }
    int32_t pt[2] = {x, (int32_t)y};
    int32_t when = net_delay() + I(int32_t, 0x17dd);
    uint8_t *r = P(uint8_t *, u, 0x39d);
    flight_set_24(r, (float)pt[0], (float)(int32_t)pt[1]);
    flight_set_target(unit, pt, 2, when);
    if (I(int32_t, 0x175))
        net_send_transport((uint16_t)unit, (const uint32_t *)pt, 2, (uint32_t)when);
    return 1;
}

/* 0x1008b501: a local aircraft flies to the free cell nearest itself (rings 5 on) to land
 * (mode 3), noted in +0x24, from the clock plus the network delay, sent in a network game.
 * 1 when sent. Not reached by a test. */
int32_t __cdecl aircraft_to_drop(uint32_t unit)
{
    if (unit_is_local(unit) != 1)
        return 0;
    uint8_t *u = I(uint8_t **, ISO_UNITS)[unit & 0xffff];
    int32_t x = P(int16_t, u, 0x52);
    uint32_t y = (uint32_t)(int32_t)P(int16_t, u, 0x54);
    if (!free_cell_near(&x, &y, 5))
        return 0;
    int32_t pt[2] = {x, (int32_t)y};
    int32_t when = I(int32_t, 0x17dd) + net_delay();
    flight_set_24(P(uint8_t *, u, 0x39d), (float)pt[0], (float)pt[1]);
    flight_set_target(unit, pt, 3, when);
    if (I(int32_t, 0x175))
        net_send_transport((uint16_t)unit, (const uint32_t *)pt, 3, (uint32_t)when);
    return 1;
}
