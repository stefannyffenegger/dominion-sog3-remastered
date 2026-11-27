/* The game logic, 0x100401fa-0x10041277 (the parts reached): in a network game, a
 * transport's move and its cargo, and a unit's attack target and fire order, to and from
 * the other players. */
#include "iso_core.h"
#include "netflags.h"
#include "netcargo.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define transport_mode ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x1008a0c1)
#define transport_go ORIG(void(__cdecl *)(uint32_t, int32_t *, uint32_t, uint32_t), 0x1008981d)
#define unit_set_action ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int), 0x1009cf5b)
#define unit_set_target ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x100dcabd)
#define unit_drop_cargo ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x10071766)
#define vehicle_take ORIG(int(__cdecl *)(uint32_t, uint32_t), 0x100715b7)
#define unit_board ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x10071e81)
#define fn_10071f48 ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x10071f48)
#define MSG_TRANSPORT 0xc54
#define MSG_CARGO 0xc57
#define MSG_ATTACK 0xc5b
#define MSG_FIRE 0xc5c

#pragma pack(push, 1)
typedef struct {
    uint32_t time;
    uint16_t id;
    uint32_t t18, t1c, t20; /* the transport record's (+0x39d) +0x18, +0x1c, +0x20 */
    uint8_t t10;            /* and its +0x10 */
    uint32_t pos[2];
    uint8_t arg;
    uint8_t moving;         /* the record's +0xc4 is 9 or 10 */
} TransportMsg;             /* 29 bytes */

typedef struct {
    uint32_t time;          /* now plus the network delay */
    uint16_t id, other;
    uint8_t kind;
} CargoMsg;                 /* 9 bytes */

typedef struct {
    uint32_t time;
    uint16_t id, target;
    uint8_t unset;          /* the original leaves it unset */
    uint8_t flags;
} AttackMsg;                /* 10 bytes */

typedef struct {
    uint32_t time;          /* the unit's +0x199 */
    uint16_t id, target;
    uint8_t flags;          /* bit 2: +0x10e bit 17, bit 3: +0x10e bit 3 */
    uint16_t x, y;
    uint8_t facing;         /* +0x79 */
} FireMsg;                  /* 14 bytes */
#pragma pack(pop)
_Static_assert(sizeof(TransportMsg) == 0x1d && sizeof(CargoMsg) == 9 && sizeof(AttackMsg) == 10 &&
                   sizeof(FireMsg) == 14,
               "message sizes");

/* 0x100401fa: transport `id` goes to `pos` (0xc54) */
uint32_t __cdecl net_send_transport(uint16_t id, const uint32_t *pos, uint8_t arg, uint32_t time)
{
    uint8_t *u = iso_unit(id);
    if (!u)
        return 0;
    uint8_t *t = P(uint8_t *, u, 0x39d);
    TransportMsg m;
    m.time = time;
    m.id = id;
    m.t18 = P(uint32_t, t, 0x18);
    m.t1c = P(uint32_t, t, 0x1c);
    m.t20 = P(uint32_t, t, 0x20);
    m.t10 = P(uint8_t, t, 0x10);
    m.pos[0] = pos[0];
    m.pos[1] = pos[1];
    m.arg = arg;
    m.moving = P(int32_t, t, 0xc4) == 10 || P(int32_t, t, 0xc4) == 9;
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_TRANSPORT, &m, sizeof m);
}

/* 0x1004030d: a transport's move: a moving one first takes the record's three values and
 * mode (0x1008a0c1), then goes (0x1008981d). 0 for a unit gone or dead */
uint32_t __cdecl net_receive_transport(uint32_t unused, int32_t from, const uint8_t *m)
{
    (void)unused;
    (void)from;
    const TransportMsg *t = (const TransportMsg *)m;
    uint8_t *u = iso_unit(t->id);
    if (!u || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    uint8_t *r = P(uint8_t *, u, 0x39d);
    if (t->moving) {
        P(uint32_t, r, 0x18) = t->t18;
        P(uint32_t, r, 0x1c) = t->t1c;
        P(uint32_t, r, 0x20) = t->t20;
        transport_mode(t->id, t->t10);
    }
    int32_t pos[2] = {(int32_t)t->pos[0], (int32_t)t->pos[1]};
    transport_go(t->id, pos, t->arg, t->time);
    return 1;
}

/* 0x10040706: a cargo event between unit `id` and `other` (0xc57) */
void __cdecl net_send_cargo(uint16_t id, uint16_t other, uint8_t kind)
{
    CargoMsg m;
    m.id = id;
    m.other = other;
    m.kind = kind;
    m.time = I(uint32_t, 0x17dd) + (uint32_t)net_delay();
    dp_send(I(uint32_t, 0x1816), 0, 1, MSG_CARGO, &m, sizeof m);
}

/* 0x10040791: a cargo event. Kind 2: `other` takes action 0x3b. Otherwise, for both units
 * there and `id` alive: 0, `id` (dropping what it carried, unless +0x10e bit 0) now carries
 * `other`, which may take action 0x39; 1, 3 and 4: `other` boards, does 0x10071f48 or is
 * dropped, and `id` carries nothing */
uint32_t __cdecl net_receive_cargo(uint32_t unused, int32_t from, const uint8_t *m)
{
    (void)unused;
    (void)from;
    const CargoMsg *c = (const CargoMsg *)m;
    if (c->kind == 2 && iso_unit(c->other)) {
        unit_set_action(c->other, 0x3b, 1, 0);
        return 1;
    }
    uint8_t *u = iso_unit(c->id);
    if (!u || !iso_unit(c->other) || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    switch (c->kind) {
    case 0:
        if (!(P(uint8_t, u, 0x10e) & 1) && P(int16_t, u, 0x17d)) {
            unit_drop_cargo(P(uint16_t, u, 0x17d), c->id);
            unit_set_action(c->id, 0xf, 1, 0);
        }
        P(uint16_t, iso_unit(c->id), 0x17d) = c->other;
        if (vehicle_take(c->other, c->id))
            unit_set_action(c->other, 0x39, 1, 0);
        break;
    case 1:
        unit_board(c->other, c->id);
        P(uint16_t, iso_unit(c->id), 0x17d) = 0;
        break;
    case 3:
        fn_10071f48(c->other, c->id);
        P(uint16_t, iso_unit(c->id), 0x17d) = 0;
        break;
    case 4:
        unit_drop_cargo(c->other, c->id);
        P(uint16_t, iso_unit(c->id), 0x17d) = 0;
        break;
    }
    return 1;
}

/* 0x10040c27: unit `id` attacks `target` (0xc5b) */
void __cdecl net_send_attack(uint16_t id, uint16_t target, uint8_t flags)
{
    AttackMsg m = {0};
    m.time = I(uint32_t, 0x17dd);
    m.id = id;
    m.target = target;
    m.flags = flags;
    dp_send(I(uint32_t, 0x1816), 0, 1, MSG_ATTACK, &m, sizeof m);
}

/* 0x10040caa: a unit's attack target. It clears +0xc2 and +0x18b and takes the target;
 * flags bit 1 sets mode 0xc (+0x197), else without bit 4 mode 0xb; without bit 4, +0x181
 * becomes the sum of the two ids; bit 0 sets +0x3e bit 23. 0 for a unit gone, or dead on
 * the host */
uint32_t __cdecl net_receive_attack(uint32_t unused, int32_t from, const uint8_t *m)
{
    (void)unused;
    (void)from;
    const AttackMsg *a = (const AttackMsg *)m;
    uint8_t *u = iso_unit(a->id);
    if (!u || ((P(uint8_t, u, 0x112) >> 1 & 1) && I(int32_t, 0x148)))
        return 0;
    P(uint32_t, u, 0xc2) = 0;
    P(uint16_t, u, 0x18b) = 0;
    unit_set_target(a->id, a->target);
    if (a->flags & 2)
        P(uint8_t, u, 0x197) = 0xc;
    else if (!(a->flags & 0x10))
        P(uint8_t, u, 0x197) = 0xb;
    if (!(a->flags & 0x10))
        P(int16_t, u, 0x181) = (int16_t)(a->id + a->target);
    if (a->flags & 1)
        P(uint32_t, u, U_FLAGS) |= 0x800000;
    return 1;
}

/* 0x10040ec1: unit `id` fires at `target` (0xc5c), with its time, place and facing. The
 * third and fourth arguments are unused */
void __cdecl net_send_fire(uint16_t id, uint16_t target, uint32_t unused3, uint32_t unused4, uint8_t flags)
{
    (void)unused3;
    (void)unused4;
    uint8_t *u = iso_unit(id);
    FireMsg m;
    m.time = P(uint32_t, u, 0x199);
    m.id = id;
    m.target = target;
    m.x = P(uint16_t, u, U_X);
    m.y = P(uint16_t, u, U_Y);
    m.facing = P(uint8_t, u, 0x79);
    m.flags = flags;
    if (P(uint32_t, u, 0x10e) >> 17 & 1)
        m.flags |= 4;
    if (P(uint32_t, u, 0x10e) >> 3 & 1)
        m.flags |= 8;
    dp_send(I(uint32_t, 0x1816), 0, 1, MSG_FIRE, &m, sizeof m);
}

/* 0x10041015: a unit fires (0xc5c): it takes the target, mode 0x18 (+0x197), the time
 * (+0x199), its type's reload (+0x28 of the type into +0xdc) and +0xed/+0xee; then +0x10e
 * bit 17 (flags bit 2), else bit 3 (flags bit 3), else bit 23. The place sent is unused.
 * 0 for a unit gone, or dead on the host */
uint32_t __cdecl net_receive_fire(uint32_t unused, int32_t from, const uint8_t *m)
{
    (void)unused;
    (void)from;
    const FireMsg *f = (const FireMsg *)m;
    uint8_t *u = iso_unit(f->id);
    if (!u || ((P(uint8_t, u, 0x112) >> 1 & 1) && I(int32_t, 0x148)))
        return 0;
    unit_set_target(f->id, f->target);
    P(uint8_t, u, 0x197) = 0x18;
    P(uint32_t, u, 0x199) = f->time;
    P(uint8_t, u, 0xee) = 0;
    P(int16_t, u, 0xdc) = (int16_t)P(int32_t, P(uint8_t *, u, 0x32), 0x28);
    P(uint8_t, u, 0xed) = 1;
    if (f->flags & 4)
        P(uint32_t, u, 0x10e) |= 0x20000;
    else if (f->flags & 8)
        P(uint32_t, u, 0x10e) |= 8;
    else
        P(uint32_t, u, 0x10e) |= 0x800000;
    return 1;
}
