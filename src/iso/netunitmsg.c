/* The game logic, 0x100331ab-0x100333ad and 0x10033842-0x10033980: in a network game, a new
 * unit, a unit's facing and a unit's order, sent to the other players. */
#include "iso_core.h"
#include "netunitmsg.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define unit_is_local ORIG(int(__cdecl *)(uint32_t), 0x10010a60)
#define MSG_NEW_UNIT 0xc22
#define MSG_ORDER 0xc2c
#define MSG_FACE 0xc34

#pragma pack(push, 1)
typedef struct {
    uint32_t serial;    /* the unit's +0x149 */
    uint16_t id, x, y;
    uint8_t u7a, dir;
} FaceMsg;              /* 12 bytes */

typedef struct {
    uint32_t a8;
    uint32_t zero;
    uint32_t player;
    uint16_t id;
    uint8_t kind, a4;
    uint16_t x, y;
    uint8_t a7;
    uint16_t player_next; /* iso+0xd6cb, per player */
    uint8_t level;
    uint32_t flags;
} NewUnitMsg;           /* 28 bytes */

typedef struct {
    uint32_t serial;
    uint8_t order;
    uint16_t id, x, y;
    uint8_t facing;     /* +0x79 */
    uint32_t a, b;
} OrderMsg;             /* 20 bytes */
#pragma pack(pop)
_Static_assert(sizeof(FaceMsg) == 0xc && sizeof(NewUnitMsg) == 0x1c && sizeof(OrderMsg) == 0x14, "message sizes");

/* 0x100331ab: a local unit turned (sent in single player too, where it goes nowhere) */
uint32_t __cdecl net_send_face(uint32_t id, uint32_t unused, uint8_t dir)
{
    FaceMsg m;
    (void)unused;
    if (!unit_is_local(id))
        return 0;
    uint8_t *u = iso_unit((int)id);
    m.serial = P(uint32_t, u, 0x149);
    m.id = (uint16_t)id;
    m.x = P(uint16_t, u, U_X);
    m.y = P(uint16_t, u, U_Y);
    m.u7a = P(uint8_t, u, 0x7a);
    m.dir = dir;
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_FACE, &m, sizeof m);
}

/* 0x100332af: a unit to be made: the message comes back to every player, who then makes it */
uint32_t __cdecl net_send_new_unit(uint16_t id, uint32_t player, uint8_t kind, uint8_t a4, uint16_t x, uint16_t y,
                                   uint8_t a7, uint32_t a8, uint8_t level, uint32_t flags)
{
    NewUnitMsg m;
    if (!I(int32_t, 0x175))
        return 1;
    m.a8 = a8;
    m.zero = 0;
    m.player = player;
    m.id = id;
    m.kind = kind;
    m.a4 = a4;
    m.x = x;
    m.y = y;
    m.a7 = a7;
    m.player_next = I(uint16_t, 0xd6cb + (int32_t)player * 2);
    m.level = level;
    m.flags = flags;
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_NEW_UNIT, &m, sizeof m);
}

/* 0x10033842: an order of a local unit's */
uint32_t __cdecl net_send_order(uint32_t id, uint8_t order, uint32_t a, uint32_t b)
{
    OrderMsg m;
    if (!I(int32_t, 0x175) || !unit_is_local(id))
        return 1;
    uint8_t *u = iso_unit((int)(id & 0xffff));
    m.serial = P(uint32_t, u, 0x149);
    m.order = order;
    m.id = (uint16_t)id;
    m.x = P(uint16_t, u, U_X);
    m.y = P(uint16_t, u, U_Y);
    m.facing = P(uint8_t, u, 0x79);
    m.a = a;
    m.b = b;
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_ORDER, &m, sizeof m);
}
