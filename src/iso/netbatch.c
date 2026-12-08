/* The game logic, 0x10034aef-0x100352fd: in a network game the host collects units' health
 * changes and kills, up to ten of each, and sends them together; a player's defeat, and
 * two wall posts linked. The buffers are the
 * original's own (0x1017bb80, 0x1017bc78): the tick, the count, then 4 bytes per unit. */
#include "iso_core.h"
#include "netbatch.h"
#include "imports.h"
#include "platform.h"

#define dp_send ((uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t))imp_DPSendMsg)
#define HEALTH_BUF ((uint8_t *)ORIG_PTR(0x1017bb80))
#define KILL_BUF ((uint8_t *)ORIG_PTR(0x1017bc78))
#define HEALTH_COUNT I(uint8_t, 0xd91d)
#define KILL_COUNT I(uint8_t, 0xd91c)
#define MSG_HEALTH 0xc2e
#define MSG_KILLS 0xc2f

/* 0x10034aef: adds a unit's health (+0xd6) to the batch, on the host of a network game.
 * Mode 2, or a full batch, sends it first (mode 2 then returns the send's result). Mode 1
 * first takes the unit out again; the original's removal copies the entries onto themselves
 * and lowers the count on every pass, so it drops about half the batch instead, as ours. */
uint32_t __cdecl net_batch_health(uint32_t id, uint8_t mode)
{
    if (mode == 2 || HEALTH_COUNT == 10) {
        if (!HEALTH_COUNT)
            return 0;
        P(uint32_t, HEALTH_BUF, 0) = I(uint32_t, 0x17dd);
        HEALTH_BUF[4] = HEALTH_COUNT;
        HEALTH_COUNT = 0;
        uint32_t r = dp_send(I(uint32_t, 0x1816), 0, 1, MSG_HEALTH, HEALTH_BUF, HEALTH_BUF[4] * 4u + 5);
        if (mode == 2)
            return r;
    }
    if (mode == 1)
        for (int32_t i = 0; i < HEALTH_COUNT; i++)
            HEALTH_COUNT--;
    if (!iso_unit((int)id))
        return 0;
    if (!I(int32_t, 0x175) || !I(int32_t, 0x148))
        return 0;
    P(uint16_t, HEALTH_BUF, 5 + HEALTH_COUNT * 4) = (uint16_t)id;
    P(uint16_t, HEALTH_BUF, 7 + HEALTH_COUNT * 4) = P(uint16_t, iso_unit((int)id), 0xd6);
    HEALTH_COUNT++;
    return 1;
}

/* 0x10034dcf: adds a kill (the unit, and two values) to the batch, once per unit (bit 1 of
 * +0x112). Mode 1, or a full batch, sends it first. */
uint32_t __cdecl net_batch_kill(uint32_t id, uint8_t a, uint8_t b, uint8_t mode)
{
    if (mode == 1 || KILL_COUNT == 10) {
        if (!KILL_COUNT)
            return 0;
        P(uint32_t, KILL_BUF, 0) = I(uint32_t, 0x17dd);
        KILL_BUF[4] = KILL_COUNT;
        uint32_t r = dp_send(I(uint32_t, 0x1816), 0, 1, MSG_KILLS, KILL_BUF, KILL_BUF[4] * 4u + 5);
        for (int32_t i = 0; i < KILL_COUNT; i++)
            P(uint16_t, KILL_BUF, 5 + i * 4) = 0;
        KILL_COUNT = 0;
        if (mode == 1)
            return r;
    }
    uint8_t *u = iso_unit((int)id);
    if (!u || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    if (!I(int32_t, 0x175) || !I(int32_t, 0x148))
        return 0;
    P(uint8_t, u, 0x112) |= 2;
    P(uint16_t, KILL_BUF, 5 + KILL_COUNT * 4) = (uint16_t)id;
    KILL_BUF[8 + KILL_COUNT * 4] = a;
    KILL_BUF[7 + KILL_COUNT * 4] = b;
    KILL_COUNT++;
    return 1;
}

#define CS_QUEUE ((PlatMutex *)ORIG_PTR(0x1017bb68))

/* 0x100350a3: in a network game the host tells everyone that `player` lost (0xc4a: the
 * tick, `how`, the player), also putting the message in its own queue (+0x1ac7 at +0x1aed,
 * 0x14 bytes, from the local player; the queue starts again when fewer than 0x200 bytes
 * are left of 0x20000), or with `drop` takes the player out of the session. 0 when it is
 * not the host. Not reached by a test. */
uint32_t __cdecl net_send_defeat(uint32_t player, uint8_t how, int32_t drop)
{
    if (!I(int32_t, 0x175) || !I(int32_t, 0x148))
        return 0;
    if (drop)
        return ((uint32_t(__cdecl *)(uint32_t, uint32_t))imp_DPDestroyPlayerRemote)(I(uint32_t, 0x1816), player + 1);
    if (I(int32_t, 0xd813))
        plat_mutex_lock(CS_QUEUE);
    uint8_t *q = IP(uint8_t *, 0x1ac7) + I(uint32_t, 0x1aed);
    P(uint32_t, q, 6) = 0xc4a;
    P(uint32_t, q, 10) = I(uint32_t, 0x17dd);
    P(uint32_t, q, 0xf) = player;
    q[0xe] = how;
    q[0x13] = 0;
    P(uint32_t, q, 0) = I(uint32_t, 0x1b65) + 1;
    P(int16_t, q, 4) = 0x14;
    I(uint32_t, 0x1aed) += (uint32_t)(int32_t)P(int16_t, q, 4);
    if (I(uint32_t, 0x1aed) + 0x200 > 0x20000)
        I(uint32_t, 0x1aed) = 0;
    if (I(int32_t, 0xd813))
        plat_mutex_unlock(CS_QUEUE);
    return dp_send(I(uint32_t, 0x1816), 0, 1, 0xc4a, q + 10, 10);
}

/* 0x1003527c: everyone hears that wall posts `a` and `b` are linked (0xc35: the tick,
 * both ids, `how`). Not reached by a test. */
uint32_t __cdecl net_send_wall(uint16_t a, uint16_t b, uint32_t how)
{
    uint8_t m[0xc];
    P(uint32_t, m, 0) = I(uint32_t, 0x17dd);
    P(uint16_t, m, 4) = a;
    P(uint16_t, m, 6) = b;
    P(uint32_t, m, 8) = how;
    return dp_send(I(uint32_t, 0x1816), 0, 1, 0xc35, m, sizeof m);
}
