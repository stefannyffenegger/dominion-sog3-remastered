/* The game logic, 0x1003cc18-0x1003d10b: in a network game, another player's upgrade and
 * sales arriving, and a unit's state to the other players. */
#include "iso_core.h"
#include "netflags.h"
#include "netsellin.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define structure_upgraded ORIG(void(__cdecl *)(uint32_t), 0x100ed918)
#define sell_unit ORIG(int32_t(__stdcall *)(uint8_t *, uint32_t), 0x1009ff5a) /* IsoSellUnit */
#define MSG_SOLD 0xc3b
#define MSG_UNIT_STATE 0xc3c

_Static_assert(sizeof(SellMsg) == 6, "message size");

#pragma pack(push, 1)
typedef struct {
    uint32_t time;      /* now plus the network delay */
    uint16_t id;
    uint8_t bit0, bit1; /* bits 0 and 1 of +0x3e */
    uint16_t health;    /* +0xd6 */
} UnitStateMsg;         /* 10 bytes */
#pragma pack(pop)
_Static_assert(sizeof(UnitStateMsg) == 10, "message size");

static uint8_t *live_unit(uint16_t id)
{
    uint8_t *u = iso_unit(id);
    return u && !(P(uint8_t, u, 0x112) >> 1 & 1) ? u : 0;
}

/* 0x1003cc18: a unit's upgrade (net_send_upgrade, 0xc38): a structure in state 1 (+0x30)
 * takes the upgraded values. 0 when the unit is gone, dead or of another type than sent */
uint32_t __cdecl net_receive_upgrade(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    uint16_t id = P(uint16_t, m, 4);
    if (!id)
        return 1;
    uint8_t *u = live_unit(id);
    if (!u || P(uint32_t, u, U_ID_TYPE) != P(uint8_t, m, 6))
        return 0;
    if (P(int32_t, u, U_ID_TYPE) > 0x3f && P(uint8_t, u, 0x30) == 1) {
        structure_upgraded(id);
        P(uint16_t, u, 0xda) = P(uint16_t, m, 7);
        P(uint16_t, u, 0xe8) = P(uint16_t, m, 9);
        P(uint16_t, u, 0xde) = P(uint16_t, m, 0xb);
        P(uint16_t, u, 0xe2) = P(uint16_t, m, 0xd);
    }
    return 1;
}

/* 0x1003cdd0: on the host, a player sells a unit: it is sold now, marked dead, and the sale
 * goes to everyone with the tick (written into the message) */
uint32_t __cdecl net_receive_sell_request(uint8_t *iso, int32_t from, SellMsg *m)
{
    (void)from;
    g_iso = iso;
    if (!I(int32_t, 0x148))
        return 0;
    if (!live_unit(m->id))
        return 0;
    sell_unit(iso, m->id);
    m->tick = I(uint32_t, 0x17dd);
    uint8_t *u = iso_unit(m->id);
    P(uint32_t, u, 0x149) = m->tick;
    P(uint8_t, u, 0x112) |= 2;
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_SOLD, m, sizeof *m);
}

/* 0x1003cf12: the host's sale (0xc3b) */
uint32_t __cdecl net_receive_sell(uint8_t *iso, int32_t from, const SellMsg *m)
{
    (void)from;
    g_iso = iso;
    if (!live_unit(m->id))
        return 0;
    sell_unit(iso, m->id);
    uint8_t *u = iso_unit(m->id);
    P(uint32_t, u, 0x149) = m->tick;
    P(uint8_t, u, 0x112) |= 2;
    return 1;
}

/* 0x1003d00d: a unit's health and two flags to everyone (0xc3c) */
void __cdecl net_send_unit_state(uint16_t id)
{
    uint8_t *u = iso_unit(id);
    UnitStateMsg m;
    m.health = P(uint16_t, u, 0xd6);
    m.id = id;
    m.bit0 = P(uint8_t, u, U_FLAGS) & 1;
    m.bit1 = (uint8_t)(P(uint32_t, u, U_FLAGS) >> 1) & 1;
    m.time = I(uint32_t, 0x17dd) + (uint32_t)net_delay();
    dp_send(I(uint32_t, 0x1816), 0, 1, MSG_UNIT_STATE, &m, sizeof m);
}
