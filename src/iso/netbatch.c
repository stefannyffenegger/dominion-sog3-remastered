/* The game logic, 0x10034aef-0x100350a3: in a network game the host collects units' health
 * changes and kills, up to ten of each, and sends them together. The buffers are the
 * original's own (0x1017bb80, 0x1017bc78): the tick, the count, then 4 bytes per unit. */
#include "iso_core.h"
#include "netbatch.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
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
