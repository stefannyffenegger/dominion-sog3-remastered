/* The game logic, 0x10041fe4-0x10042b05: in a network game, the players other than the host
 * time the round trip to it (the host sends the message back), send it their men and
 * materials, and a unit's target cleared over the network. */
#include "iso_core.h"
#include "netping.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define unit_set_target ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x100dcabd)
#define NET_LOCK ((LPCRITICAL_SECTION)ORIG_PTR(0x1017bc28))
#define TRIP(p) I(uint32_t, (p) * ISO_PLAYER_SIZE + 0x2fc0)
#define NETFLAGS(p) I(uint16_t, (p) * ISO_PLAYER_SIZE + 0x2fc7)
#define LONGEST I(uint32_t, 0xd85b)      /* this player's longest trip since the last ping */
#define HOST_LONGEST I(uint32_t, 0xd887) /* the host: the longest any player sent */
#define MSG_PING 0xc63
#define MSG_RESOURCES 0xc65
#define MSG_CLEAR_TARGET 0xc67

_Static_assert(sizeof(PingMsg) == 9 && sizeof(ResourcesMsg) == 0xc && sizeof(ClearTargetMsg) == 0xa, "sizes");

/* 0x10041fe4: a player other than the host sends a ping with its longest trip so far, which
 * starts over */
uint32_t __cdecl net_send_ping(void)
{
    if (I(int32_t, 0x148))
        return 0;
    PingMsg m;
    m.time = timeGetTime();
    m.player = (uint8_t)I(uint32_t, 0x1b65);
    m.longest = LONGEST;
    I(uint32_t, 0xd92a) = m.time;
    I(uint32_t, 0xd91e) = timeGetTime();
    LONGEST = 0;
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_PING, &m, sizeof m);
}

/* 0x100420ab: a ping. The host notes the longest trip and sends it back; the player that
 * sent it, when it is the last one sent, notes the trip to `from` (its id plus 1). Returns 0
 * for an older ping of its own, otherwise 1 */
uint32_t __cdecl net_receive_ping(uint32_t unused, int32_t from, const PingMsg *m)
{
    (void)unused;
    if (I(int32_t, 0xd813))
        EnterCriticalSection(NET_LOCK);
    if (m->player == I(uint32_t, 0x1b65)) {
        DWORD now = timeGetTime();
        if (I(uint32_t, 0xd92a) != m->time) {
            if (I(int32_t, 0xd813))
                LeaveCriticalSection(NET_LOCK);
            return 0;
        }
        uint32_t trip = now < m->time ? now - m->time - 1 : now - m->time;
        TRIP(from - 1) = trip; /* the original first clears it with NETFLAGS bit 3 */
        if (LONGEST < trip)
            LONGEST = trip;
    } else {
        if (I(int32_t, 0x148) && HOST_LONGEST < m->longest)
            HOST_LONGEST = m->longest;
        dp_send(I(uint32_t, 0x1816), (uint32_t)m->player + 1, 1, MSG_PING, m, sizeof *m);
    }
    if (I(int32_t, 0xd813))
        LeaveCriticalSection(NET_LOCK);
    return 1;
}

/* 0x1004275c: a player other than the host sends it its men (+0x1b97) and materials
 * (+0x1b9b), and notes iso+0xd932 as sent. Returns whether it did */
int __cdecl net_send_resources(void)
{
    if (I(int32_t, 0x148))
        return 0;
    int32_t p = I(int32_t, 0x1b65);
    ResourcesMsg m;
    m.time = I(uint32_t, 0x17dd);
    m.men = I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b97);
    m.materials = I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b9b);
    dp_send(I(uint32_t, 0x1816), 0, 1, MSG_RESOURCES, &m, sizeof m);
    I(uint32_t, 0xd92e) = I(uint32_t, 0xd932);
    return 1;
}

/* 0x10042863: on the host, a player's men and materials */
uint32_t __cdecl net_receive_resources(uint32_t unused, int32_t from, const ResourcesMsg *m)
{
    (void)unused;
    if (I(int32_t, 0x148)) {
        I(uint32_t, (from - 1) * ISO_PLAYER_SIZE + 0x1b97) = m->men;
        I(uint32_t, (from - 1) * ISO_PLAYER_SIZE + 0x1b9b) = m->materials;
    }
    return 1;
}

/* 0x100429be: to the host, unit `id`'s target cleared. Returns what the send returns */
uint32_t __cdecl net_send_clear_target(uint16_t id)
{
    ClearTargetMsg m = {0}; /* the original leaves the last four bytes unset */
    m.time = I(uint32_t, 0x17dd);
    m.id = id;
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_CLEAR_TARGET, &m, sizeof m);
}

/* 0x10042a26: a unit's target cleared: +0xc2 and +0x18b too. Returns 0 when the unit is
 * gone or +0x112 bit 1 is set, otherwise 1 */
uint32_t __cdecl net_receive_clear_target(uint32_t unused, int32_t from, const ClearTargetMsg *m)
{
    (void)unused;
    (void)from;
    uint8_t *u = iso_unit(m->id);
    if (!u || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    P(uint32_t, u, 0xc2) = 0;
    P(uint16_t, u, 0x18b) = 0;
    unit_set_target(m->id, 0);
    return 1;
}
