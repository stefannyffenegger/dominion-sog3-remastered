/* The game logic, 0x100331ab-0x10033980: in a network game, a new
 * unit, a unit's facing, a new building's ids, a unit's AI state and a unit's order, sent to the other players. */
#include "iso_core.h"
#include "netunitmsg.h"
#include "sector.h"
#include "imports.h"

#define dp_send ((uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t))imp_DPSendMsg)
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

#define BUILD GP(uint8_t *, 0x10136ad8) /* the building message being put together */
#define BUILD_SET(v_) GP_SET(uint8_t *, 0x10136ad8, v_)

/* 0x100333ad: in a network game, the other players hear of a new structure or bridge
 * made of several units (0xc4b): stage 0 starts the message (the time, player, kind,
 * `a3`, place, facing, whether placed), every stage adds unit id `id`, and stage 2 sends
 * it (0x18 bytes and 2 per id) and lets it go. 1 (also outside a network game), or 0 when
 * there is no message. The 0x48-byte message has room for 24 ids, and the count is not
 * checked. Not reached by a test. */
int32_t __cdecl net_send_build(uint32_t id, uint32_t player, uint32_t kind, uint32_t a3, int32_t x, uint32_t y,
                               uint32_t dir, uint32_t placed, int32_t time, int32_t stage)
{
    if (!I(int32_t, 0x175))
        return 1;
    if (!stage) {
        if (BUILD)
            winfree(BUILD);
        uint8_t *m = winmalloc(0x48, 0);
        BUILD_SET(m);
        P(int32_t, m, 0) = time;
        P(uint32_t, m, 8) = player;
        m[0xc] = (uint8_t)kind;
        m[0xd] = (uint8_t)a3;
        P(uint16_t, m, 0xe) = (uint16_t)x;
        P(uint16_t, m, 0x10) = (uint16_t)y;
        m[0x12] = (uint8_t)dir;
        P(uint32_t, m, 0x14) = placed != 0;
        P(uint32_t, m, 4) = 0;
        m[0x13] = 0;
    }
    uint8_t *m = BUILD;
    if (!m)
        return 0;
    P(uint16_t, m, 0x18 + m[0x13] * 2) = (uint16_t)id;
    m[0x13]++;
    if (stage == 2) {
        dp_send(I(uint32_t, 0x1816), 0, 1, 0xc4b, m, (size_t)m[0x13] * 2 + 0x18);
        winfree(m);
        BUILD_SET(0);
    }
    return 1;
}

/* 0x100335da: in a network game, a unit of this machine (`unit_is_local`) tells the others
 * its AI state `state` (0xc2a, 0x1d bytes): its +0x199, the state, id, place, facing, the
 * target and its facing (or `facing` without a target), +0x183/+0x185, the plant +0x9a and
 * two values (for state 0x43 the first is +0x3e bit 12). State 0x18 also clears +0xf0.
 * 1 when nothing is sent. Reached through a table of senders; not reached by a test. */
uint32_t __cdecl net_send_ai_state(uint8_t state, uint32_t id, uint16_t target, uint32_t a4, uint32_t a5,
                                   uint8_t facing, uint32_t v1, uint32_t v2)
{
    (void)a4;
    (void)a5;
    if (!I(int32_t, 0x175) || !unit_is_local(id))
        return 1;
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    uint8_t m[0x1d];
    P(uint32_t, m, 0) = P(uint32_t, u, 0x199);
    m[4] = state;
    P(uint16_t, m, 5) = (uint16_t)id;
    P(uint16_t, m, 7) = P(uint16_t, u, 0x52);
    P(uint16_t, m, 9) = P(uint16_t, u, 0x54);
    m[0xb] = P(uint8_t, u, 0x79);
    P(uint16_t, m, 0xc) = target;
    P(uint16_t, m, 0xe) = P(uint16_t, u, 0x183);
    P(uint16_t, m, 0x10) = P(uint16_t, u, 0x185);
    m[0x12] = target ? P(uint8_t, IPA(uint8_t *, ISO_UNITS, target), 0x79) : facing;
    P(uint16_t, m, 0x13) = P(uint16_t, u, 0x9a);
    P(uint32_t, m, 0x15) = v1;
    P(uint32_t, m, 0x19) = v2;
    if (state == 0x18)
        P(uint8_t, u, 0xf0) = 0;
    else if (state == 0x43)
        P(uint32_t, m, 0x15) = P(uint32_t, u, 0x3e) >> 12 & 1;
    return dp_send(I(uint32_t, 0x1816), 0, 1, 0xc2a, m, sizeof m);
}
