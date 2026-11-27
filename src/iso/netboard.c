/* The game logic, 0x1003e0eb-0x1003e7ab: in a network game, a local unit boarding or
 * entering another goes through the host, which answers everyone (0xc45). */
#include "iso_core.h"
#include "netflags.h"
#include "netboard.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define unit_is_local ORIG(int(__cdecl *)(uint32_t), 0x10010a60)
#define unit_set_action ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int), 0x1009cf5b)
#define unit_set_target ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x100dcabd)
#define board_start ORIG(int32_t(__cdecl *)(uint32_t, uint32_t, int32_t, int32_t, int32_t), 0x100b9c83)
#define receive_board_request ORIG(uint32_t(__cdecl *)(uint8_t *, int32_t, BoardMsg *), 0x1003e398)
#define MSG_BOARD_REQUEST 0xc44
#define MSG_BOARD 0xc45

_Static_assert(sizeof(BoardMsg) == 12, "message size");

/* 0x1003e0eb: local unit `id` boards or enters `target`. Only in a network game, for a
 * target there and not taken (+0x112 bit 0) and a unit not already asking (+0x10e bit 5).
 * A player other than the host marks the target taken and asks the host; the host handles
 * its own request at once */
uint32_t __cdecl net_send_board(uint32_t id, uint16_t target, uint8_t arg, uint8_t arg2)
{
    if (!I(int32_t, 0x175))
        return 0;
    uint8_t *t = iso_unit(target);
    if (!t || (P(uint8_t, t, 0x112) & 1))
        return 0;
    uint8_t *u = iso_unit((int)(id & 0xffff));
    if (!u || (P(uint32_t, u, 0x10e) >> 5 & 1))
        return 0;
    if (!unit_is_local(id))
        return 0;
    BoardMsg m = {0};
    m.id = (uint16_t)id;
    m.target = target;
    m.arg = arg;
    m.bit12 = (uint8_t)(P(uint32_t, u, U_FLAGS) >> 12) & 1;
    m.time = I(uint32_t, 0x17dd);
    m.arg2 = arg2;
    P(uint32_t, u, 0x10e) |= 0x20;
    if (!I(int32_t, 0x148)) {
        P(uint8_t, iso_unit(target), 0x112) |= 1;
        return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_BOARD_REQUEST, &m, sizeof m);
    }
    return receive_board_request(g_iso, I(int32_t, 0x1b65) + 1, &m);
}

/* 0x1003e398: on the host, a unit boards or enters another (0xc44): the unit takes the
 * request's bit 12, action 0x43 and the target, then 0x100b9c83 does it. The answer goes to
 * everyone with the time put off by the network delay and whether it worked (written into
 * the message). 0 outside a network game, on a player other than the host, or for units
 * gone */
uint32_t __cdecl net_receive_board_request(uint8_t *iso, int32_t from, BoardMsg *m)
{
    (void)from;
    g_iso = iso;
    if (!I(int32_t, 0x175) || !I(int32_t, 0x148))
        return 0;
    uint8_t *u = iso_unit(m->id);
    if (!u || !iso_unit(m->target) || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    P(uint32_t, u, U_FLAGS) = (P(uint32_t, u, U_FLAGS) & ~0x1000u) | (uint32_t)(m->bit12 & 1) << 12;
    unit_set_action(m->id, 0x43, 1, 0);
    unit_set_target(m->id, m->target);
    int32_t r = board_start(m->id, m->target, m->arg, (int32_t)m->time, m->arg2);
    P(uint32_t, iso_unit(m->id), 0x10e) |= 0x20;
    m->time += (uint32_t)net_delay();
    m->ok = r > 0;
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_BOARD, m, sizeof *m);
}

/* 0x1003e5b6: the host's answer (0xc45) on the other players. When it worked the unit
 * takes bit 12 and the target and boards or enters (0x100b9c83, returning its result);
 * otherwise the unit may ask again. Either way the target is free again (+0x112 bit 0) */
uint32_t __cdecl net_receive_board(uint8_t *iso, int32_t from, const BoardMsg *m)
{
    (void)from;
    g_iso = iso;
    if (!I(int32_t, 0x175) || I(int32_t, 0x148))
        return 0;
    uint8_t *u = iso_unit(m->id), *t = iso_unit(m->target);
    if (!u || !t || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    if (!m->ok) {
        P(uint32_t, u, 0x10e) &= ~0x20u;
        P(uint8_t, t, 0x112) &= 0xfe;
        return 0;
    }
    P(uint32_t, u, U_FLAGS) = (P(uint32_t, u, U_FLAGS) & ~0x1000u) | (uint32_t)(m->bit12 & 1) << 12;
    unit_set_target(m->id, m->target);
    P(uint32_t, u, 0x10e) |= 0x20;
    P(uint8_t, t, 0x112) &= 0xfe;
    return (uint32_t)board_start(m->id, m->target, m->arg, (int32_t)m->time, 1);
}
