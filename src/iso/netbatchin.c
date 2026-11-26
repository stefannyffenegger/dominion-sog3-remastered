/* The game logic, 0x10039980-0x10039eed: on the players other than the host, the host's
 * batches (netbatch.c) arriving: the tick, the count, then 4 bytes per unit from +5. */
#include "iso_core.h"
#include "netkill.h"
#include "netbatchin.h"

#define unit_hit ORIG(void(__cdecl *)(uint32_t), 0x1000e7e2)
#define unit_order ORIG(void(__cdecl *)(uint32_t, uint32_t, int32_t, int32_t), 0x1009cc91)
#define unit_set_action ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int), 0x1009cf5b)
#define kill_unit ORIG(void(__cdecl *)(uint32_t, uint32_t, uint32_t, uint32_t), 0x100313e0)
#define GONE_ID(i) G(int16_t, 0x1017bca8 + (i) * 2) /* units replaced lately (netunitin.c) */
#define GONE_AT(i) G(uint32_t, 0x1017bc00 + (i) * 4)
#define COUNT(m) P(uint8_t, m, 4)
#define ENTRY_ID(m, i) P(uint16_t, m, 5 + (i) * 4)

/* 0x10039980: health changes: each unit takes its health (+0xd6) and is hit. Stops with 0
 * at a unit gone or dead (the units before it are done) */
uint32_t __cdecl net_receive_health(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    if (I(int32_t, 0x148))
        return 0;
    for (int i = 0; i < COUNT(m); i++) {
        uint8_t *u = iso_unit(ENTRY_ID(m, i));
        if (!u || (P(uint8_t, u, 0x112) >> 1 & 1))
            return 0;
        P(uint16_t, u, 0xd6) = P(uint16_t, m, 7 + i * 4);
        unit_hit(ENTRY_ID(m, i));
    }
    return 1;
}

/* 0x10039b79: kills. A unit replaced in the last 2 seconds (its slot found in the table of
 * netunitin.c, which then forgets it) ends the batch with 1, the units after it skipped; a
 * unit gone ends it with 0. Otherwise the unit's health goes to 0 and it dies: by the
 * player in the entry's +2 when its +3 is set, else in place (order 'L', action 0x1a,
 * +0x10e bit 20); either way it is marked dead (+0x112 bit 1) */
uint32_t __cdecl net_receive_kills(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    if (I(int32_t, 0x148))
        return 0;
    for (int i = 0; i < COUNT(m); i++) {
        int16_t id = (int16_t)ENTRY_ID(m, i);
        if (!id)
            continue;
        for (int8_t k = 0; k < 10; k++) {
            if (id != GONE_ID(k))
                continue;
            DWORD now = timeGetTime();
            uint32_t age = now < GONE_AT(k) ? now - GONE_AT(k) - 1 : now - GONE_AT(k);
            GONE_ID(k) = 0;
            GONE_AT(k) = 0;
            if (age < 2000)
                return 1;
        }
        uint8_t *u = iso_unit((uint16_t)id);
        if (!u)
            return 0;
        P(uint16_t, u, 0xd6) = 0;
        if (!P(uint8_t, m, 8 + i * 4)) {
            unit_order((uint16_t)id, 0x4c, 1, 0);
            unit_set_action((uint16_t)id, 0x1a, 1, 0);
            P(uint32_t, u, 0x10e) |= 0x100000;
        } else {
            kill_unit((uint16_t)id, P(uint8_t, m, 7 + i * 4), 0, 0);
        }
        P(uint8_t, u, 0x112) |= 2;
    }
    return 1;
}
