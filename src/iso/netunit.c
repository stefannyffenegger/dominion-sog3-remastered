/* The game logic, 0x1003ca26-0x1003cb82: telling the other players about a new unit. */
#include "iso_core.h"
#include "netunit.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define structure_added ORIG(void(__cdecl *)(uint32_t), 0x100ed918)
#define MSG_NEW_UNIT 0xc38

#pragma pack(push, 1)
typedef struct {
    uint32_t tick;
    uint16_t id;
    uint8_t type;   /* the low byte of +0xc */
    uint16_t a, b, c, d; /* the unit's +0xda, +0xe8, +0xde, +0xe2 */
} NewUnitMsg;
#pragma pack(pop)

/* 0x1003ca26: for a structure (+0xc 0x40 and up) first 0x100ed918; outside a network game
 * that is all. Otherwise the unit goes to everyone (15 bytes). */
uint32_t __cdecl net_send_new_unit(uint32_t id)
{
    uint8_t *u = iso_unit((int)(id & 0xffff));
    NewUnitMsg m;
    if (P(int32_t, u, U_ID_TYPE) >= 0x40) {
        structure_added(id);
        if (!I(int32_t, 0x175))
            return 1;
    }
    u = iso_unit((int)(id & 0xffff));
    m.tick = I(uint32_t, 0x17dd);
    m.id = (uint16_t)id;
    m.type = P(uint8_t, u, U_ID_TYPE);
    m.a = P(uint16_t, u, 0xda);
    m.b = P(uint16_t, u, 0xe8);
    m.c = P(uint16_t, u, 0xde);
    m.d = P(uint16_t, u, 0xe2);
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_NEW_UNIT, &m, sizeof m);
}
