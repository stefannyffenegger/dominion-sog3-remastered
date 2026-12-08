/* The game logic: small messages to the other players (0x1003bf32, 0x1003d5e2-0x1003d98d,
 * 0x1003de7e-0x1003e02d, 0x1003f7dd-0x1003fe66, 0x1003dc38, 0x100400ef, 0x10040572, 0x10040b06,
 * 0x10041277), each the tick and a few values. Their receivers are in netreceive.c's
 * table. Not reached by a test. */
#include "iso_core.h"
#include "netsmall.h"
#include "nethandlers.h"
#include "playerstate.h"
#include "netflags.h"
#include "imports.h"

#define dp_send ((uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t))imp_DPSendMsg)
#define net_delay_ticks ((int32_t(__cdecl *)(void))(void *)&net_delay)
#define SEND(type, m) dp_send(I(uint32_t, 0x1816), 0, 1, (type), (m), sizeof(m))
/* the tick a network delay ahead, when the others act on it */
static uint32_t ahead(void) { return I(uint32_t, 0x17dd) + (uint32_t)net_delay_ticks(); }

/* the unit is none, gone, or the local player's (the others' units are not announced) */
static int ours(uint16_t id)
{
    uint8_t *u;
    return !id || !(u = IPA(uint8_t *, ISO_UNITS, id)) || P(uint8_t, u, 0x14) == I(uint32_t, 0x1b65);
}

/* 0x1003bf32: a player's resources for the others (0xc53: the tick, the player, men,
 * material, how: 0 set, 1 add, 2 take away) */
uint32_t __cdecl net_send_player_res(uint32_t a, uint32_t b, uint32_t c, uint8_t d)
{
    uint8_t m[0x11];
    P(uint32_t, m, 0) = I(uint32_t, 0x17dd);
    P(uint32_t, m, 4) = a;
    P(uint32_t, m, 8) = b;
    P(uint32_t, m, 0xc) = c;
    m[0x10] = d;
    return dp_send(I(uint32_t, 0x1816), 0, 1, 0xc53, m, sizeof m);
}

static uint32_t send_id(int type, uint16_t id, int with, uint8_t v)
{
    if (!ours(id))
        return 0;
    uint8_t m[7];
    P(uint32_t, m, 0) = I(uint32_t, 0x17dd);
    P(uint16_t, m, 4) = id;
    m[6] = v;
    return dp_send(I(uint32_t, 0x1816), 0, 1, type, m, with ? 7 : 6);
}

/* 0x1003d5e2: message 0xc3d about unit `id` (the tick, the id); 0 for another player's */
uint32_t __cdecl net_send_msg_c3d(uint16_t id) { return send_id(0xc3d, id, 0, 0); }

/* 0x1003d74e: message 0xc3e, a new main plant (the tick, the id); 0 for another player's */
uint32_t __cdecl net_send_main_plant(uint16_t id) { return send_id(0xc3e, id, 0, 0); }

/* 0x1003d8ba: message 0xc5f about unit `id` with a byte; 0 for another player's */
uint32_t __cdecl net_send_msg_c5f(uint16_t id, uint8_t v) { return send_id(0xc5f, id, 1, v); }

/* 0x1003de7e: message 0xc42 for the tick ahead: a unit id and a value */
uint32_t __cdecl net_send_c42(uint16_t id, uint32_t v)
{
    uint8_t m[10];
    P(uint32_t, m, 0) = ahead();
    P(uint16_t, m, 4) = id;
    P(uint32_t, m, 6) = v;
    return SEND(0xc42, m);
}

/* 0x1003df97: message 0xc43 for the tick ahead: two unit ids and two values */
uint32_t __cdecl net_send_c43(uint16_t a, uint16_t b, uint32_t v, uint16_t w)
{
    uint8_t m[0xe];
    P(uint32_t, m, 0) = ahead();
    P(uint16_t, m, 4) = a;
    P(uint16_t, m, 6) = b;
    P(uint32_t, m, 8) = v;
    P(uint16_t, m, 0xc) = w;
    return SEND(0xc43, m);
}

static uint32_t send_two(int type, uint8_t a, uint8_t b)
{
    if (!I(int32_t, 0x175))
        return 1;
    uint8_t m[6];
    P(uint32_t, m, 0) = I(uint32_t, 0x17dd);
    m[4] = a;
    m[5] = b;
    if (type == 0xc84 && I(int32_t, 0x148))
        game_continues();
    return SEND(type, m);
}

/* 0x1003f7dd, 0x1003f943, 0x1003fb87: messages 0xc80, 0xc82, 0xc84 (the tick and two
 * bytes; 1 outside a network game). Before 0xc84 the host also runs 0x100b1e8d. */
uint32_t __cdecl net_send_ally_offer(uint8_t a, uint8_t b) { return send_two(0xc80, a, b); }
uint32_t __cdecl net_send_ally_break(uint8_t a, uint8_t b) { return send_two(0xc82, a, b); }
uint32_t __cdecl net_send_ally_accept(uint8_t a, uint8_t b) { return send_two(0xc84, a, b); }

/* 0x100400ef: the host tells the others (0xc4f, for the tick ahead) that unit `id` goes to
 * player `player`; 0 elsewhere */
uint32_t __cdecl net_send_change_player(uint16_t id, uint8_t player)
{
    if (!I(int32_t, 0x148))
        return 0;
    uint8_t m[7];
    P(uint32_t, m, 0) = ahead();
    P(uint16_t, m, 4) = id;
    m[6] = player;
    return SEND(0xc4f, m);
}

/* 0x1003fe66: unit `id` and its target (+0x17d) for the tick ahead (0xc4e); the host
 * handles it at once itself (`net_in_c4e`) instead of sending it */
void __cdecl net_send_c4e(uint16_t id)
{
    uint8_t m[8];
    P(uint32_t, m, 0) = ahead();
    P(uint16_t, m, 4) = id;
    P(uint16_t, m, 6) = P(uint16_t, IPA(uint8_t *, ISO_UNITS, id), 0x17d);
    if (!I(int32_t, 0x148))
        SEND(0xc4e, m);
    else
        net_in_c4e(g_iso, I(int32_t, 0x1b65) + 1, m);
}

/* 0x10040572: message 0xc56 about unit `id`: a value and two points (as 16-bit numbers);
 * 0 for no unit */
uint32_t __cdecl net_send_c56(uint16_t id, const int32_t *a, const int32_t *b, uint32_t v)
{
    if (!IPA(uint8_t *, ISO_UNITS, id))
        return 0;
    uint8_t m[0xe];
    P(uint32_t, m, 0) = v;
    P(uint16_t, m, 4) = id;
    P(uint16_t, m, 6) = (uint16_t)a[0];
    P(uint16_t, m, 8) = (uint16_t)a[1];
    P(uint16_t, m, 0xa) = (uint16_t)b[0];
    P(uint16_t, m, 0xc) = (uint16_t)b[1];
    return SEND(0xc56, m);
}

/* 0x10040b06: message 0xc59 (the tick, a unit, a byte) */
uint32_t __cdecl net_send_c59(uint16_t id, uint8_t v)
{
    uint8_t m[7];
    P(uint32_t, m, 0) = I(uint32_t, 0x17dd);
    P(uint16_t, m, 4) = id;
    m[6] = v;
    return SEND(0xc59, m);
}

/* 0x10041277: message 0xc5e (the tick, a byte, a unit), a unit entering a building */
uint32_t __cdecl net_send_c5e(uint8_t v, uint16_t id)
{
    uint8_t m[7];
    P(uint32_t, m, 0) = I(uint32_t, 0x17dd);
    m[4] = v;
    P(uint16_t, m, 5) = id;
    return SEND(0xc5e, m);
}

/* 0x1003dc38: message 0xc40 for the tick ahead: unit `id`'s place, facing and order
 * (+0x147) and a byte */
uint32_t __cdecl net_send_c40(uint16_t id, uint8_t v)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    uint8_t m[0xd];
    P(uint16_t, m, 4) = id;
    P(uint16_t, m, 6) = P(uint16_t, u, 0x52);
    P(uint16_t, m, 8) = P(uint16_t, u, 0x54);
    m[0xa] = P(uint8_t, u, 0x79);
    m[0xb] = P(uint8_t, u, 0x147);
    m[0xc] = v;
    P(uint32_t, m, 0) = ahead();
    return SEND(0xc40, m);
}
