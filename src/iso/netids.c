/* The game logic, 0x10038540-0x10038a0b: in a network game, unit ids handed out in
 * advance, and a joining player's list of units: the replies to its request, and its
 * side of them. Not reached by a test. */
#include "iso_core.h"
#include "mainloop.h"
#include "netids.h"
#include "engineexp.h"
#include "imports.h"
#include "platform.h"

#define dp_send ((uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t))imp_DPSendMsg)
#define IDS ((uint16_t *)ORIG_PTR(0x1017bc40)) /* the ids, up to 24 */
#define ID_COUNT G(uint8_t, 0x1017bcf0)
#define ID_NEXT G(uint8_t, 0x1017bc70)
#define dp_latency ((uint32_t(__cdecl *)(uint32_t, uint32_t))imp_DPGetPlayerLatency) /* DPGetPlayerLatency */
#define CS_CLOCK ((PlatMutex *)ORIG_PTR(0x1017c788))

/* 0x10038540: without `take`, `*count` ids from `ids` are kept; with it, the next kept id
 * goes to `*ids` and `*count` becomes the number left */
void __cdecl net_take_ids(uint16_t *ids, uint8_t *count, int32_t take)
{
    if (!take) {
        ID_COUNT = *count;
        memcpy(IDS, ids, (size_t)ID_COUNT * 2);
        ID_NEXT = 0;
    } else {
        *ids = IDS[ID_NEXT];
        ID_NEXT++;
        *count = (uint8_t)(ID_COUNT - ID_NEXT);
    }
}

/* 0x1003871f: sends player `to` (0xc24, 0x1c bytes) the next unit after id `after` (up
 * to 1999): its owner, id, type, side, place and facing. 0 when there is none, else what
 * the send returns. (Bytes 0-7 and 0x15-0x1b were stack contents; 0 here.) */
uint32_t __cdecl net_send_unit_info(uint8_t *iso, int32_t to, uint32_t after)
{
    g_iso_SET(iso);
    uint16_t id = (uint16_t)after;
    uint8_t *u;
    do {
        id++;
        if (id > 1999)
            return 0;
    } while (!(u = IPA(uint8_t *, ISO_UNITS, id)));
    uint8_t m[0x1c] = {0};
    P(uint32_t, m, 8) = P(uint8_t, u, 0x14);
    P(uint16_t, m, 0xc) = id;
    m[0xe] = P(uint8_t, u, 0xc);
    m[0xf] = P(uint8_t, u, 0x16);
    P(uint16_t, m, 0x10) = P(uint16_t, u, 0x52);
    P(uint16_t, m, 0x12) = P(uint16_t, u, 0x54);
    m[0x14] = P(uint8_t, u, 0x79);
    return dp_send(I(uint32_t, 0x1816), (uint32_t)to, 1, 0xc24, m, sizeof m);
}

/* 0x10038883: the other half of that reply has nothing to send: 0 */
uint32_t __cdecl net_unit_info_none(uint8_t *iso, int32_t to, uint32_t after)
{
    (void)to;
    (void)after;
    g_iso_SET(iso);
    return 0;
}

/* 0x1003889d: tells player `to` the list is complete (0xc28: the game clock, the tick
 * +0x17dd and +0xd893; bytes 8-11 were stack contents, 0 here) */
uint32_t __cdecl net_send_units_done(uint8_t *iso, int32_t to)
{
    (void)iso;
    uint32_t m[4] = {game_clock(), I(uint32_t, 0x17dd), 0, I(uint32_t, 0xd893)};
    return dp_send(I(uint32_t, 0x1816), (uint32_t)to, 1, 0xc28, m, sizeof m);
}

/* 0x100385dc (0xc24, net_send_unit_info's message, at the joining player): the unit is
 * made here unless it is already there with the same type (`IsoAddUnitC` with the next id
 * +0x1ad1), and the sender is asked for the next one (0xc25 with the id). 0 when the
 * unit's slot is empty here (the original's first test makes the making branch's own
 * test for that unreachable), or when making it failed. */
uint32_t __cdecl net_in_unit_info(uint8_t *iso, int32_t from, const uint8_t *m)
{
    g_iso_SET(iso);
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, P(uint16_t, m, 0xc));
    if (!u)
        return 0;
    if (P(uint32_t, u, 0xc) != m[0xe]) {
        I(uint32_t, 0x1ad1) = P(uint16_t, m, 0xc);
        if (!IsoAddUnitC(iso, P(uint32_t, m, 8), m[0xe], m[0xf], P(int16_t, m, 0x10),
                         (uint32_t)(int32_t)P(int16_t, m, 0x12), m[0x14], 0, m[0x17], 0))
            return 0;
    }
    return dp_send(I(uint32_t, 0x1816), (uint32_t)from, 1, 0xc25, m + 0xc, 4);
}

/* 0x100388f9 (0xc28, net_send_units_done's message): the joining player takes the
 * sender's clocks, each moved on by the sender's latency (the network clock +0xd877 by
 * latency / 5, the tick by latency / (speed x 5), +0xd893 by latency / (+0xd897 x 5)), and
 * the waiting handler (+0x1add) is told the list is complete */
void __cdecl net_in_units_done(uint8_t *iso, int32_t from, const uint32_t *m)
{
    (void)iso;
    plat_mutex_lock(CS_CLOCK);
    I(uint32_t, 0xd877) = m[0] + dp_latency(I(uint32_t, 0x1816), (uint32_t)from) / 5;
    plat_mutex_unlock(CS_CLOCK);
    I(uint32_t, 0x17dd) = m[1] + dp_latency(I(uint32_t, 0x1816), (uint32_t)from) / (I(uint32_t, 0xd863) * 5);
    I(uint32_t, 0xd893) = m[3] + dp_latency(I(uint32_t, 0x1816), (uint32_t)from) / (I(uint32_t, 0xd897) * 5);
    uint8_t msg[0x22] = {0};
    P(uint32_t, msg, 2) = I(uint32_t, 0x1add);
    msg[9] = 0;
    RtRunMsg(IP(void *, ISO_APP), msg);
}
