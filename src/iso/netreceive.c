/* The game logic, 0x1004320f-0x1004527f: in a network game, the session's messages handed
 * to the game: system messages (a player gone), and the game's own messages, each to its
 * handler, straight from the session or through the game's queue. */
#include "iso_core.h"
#include "netids.h"
#include "netpause.h"
#include "netreceive.h"
#include "nethandlers.h"
#include "netping.h"
#include "netticks.h"
#include "netexports.h"
#include "netstart.h"
#include "crt.h"
#include "imports.h"
#include "platform.h"

#define transfer_buf ((uint8_t *(__cdecl *)(uint32_t))imp_DPGetTransferBuf) /* DPGetTransferBuf */
/* sending all units to a player: the next unit after one (0xc24; 0 when none is left), a
 * stub that returns 0, and the end (0xc28) */
#define NET_LOCK ((PlatMutex *)ORIG_PTR(0x1017bc28))
#define NETFLAGS(p) I(uint16_t, (p) * ISO_PLAYER_SIZE + 0x2fc7)

/* a player gone: unless it already left (flag 8), it gets flag 5 and iso+0xd949 is set */
static void mark_gone(int32_t p)
{
    if (I(int32_t, 0xd813))
        plat_mutex_lock(NET_LOCK);
    if (!(NETFLAGS(p) >> 8 & 1)) {
        NETFLAGS(p) |= 0x20;
        I(uint8_t, 0xd949) = 1;
    }
    if (I(int32_t, 0xd813))
        plat_mutex_unlock(NET_LOCK);
}

/* 0x1004320f: a system message of the session: 5, player `from` (its id plus 1) gone; 0x31,
 * this player gone. Returns 0 outside a network game, otherwise 1 */
uint32_t __stdcall IsoReceiveSysMsg(uint8_t *iso, int32_t from, int32_t type)
{
    g_iso_SET(iso);
    if (!iso || !I(int32_t, 0x175))
        return 0;
    if (type == 5)
        mark_gone(from - 1);
    else if (type == 0x31)
        mark_gone(I(int32_t, 0x1b65));
    return 1;
}

/* the handlers that take (iso, from, message) */
static const struct {
    uint16_t type;
    uint32_t addr;
} handlers[] = {
    {0xbb9, 0x10031996}, {0xbba, 0x10032169}, {0xbbb, 0x10031c81}, {0xbbe, 0x1003194c}, {0xc1d, 0x100352fd},
    {0xc1e, 0x10035a49}, {0xc1f, 0x10035def}, {0xc20, 0x10036f47}, {0xc21, 0x100376d0}, {0xc22, 0x10037e57},
    {0xc24, 0x100385dc}, {0xc26, 0x10038869}, {0xc28, 0x100388f9}, {0xc2e, 0x10039980}, {0xc2f, 0x10039b79},
    {0xc30, 0x1003a42e}, {0xc31, 0x1003b137}, {0xc34, 0x100372ca}, {0xc35, 0x1003b986}, {0xc36, 0x1003baef},
    {0xc37, 0x1003c2fc}, {0xc38, 0x1003cc18}, {0xc3a, 0x1003cdd0}, {0xc3b, 0x1003cf12}, {0xc3c, 0x1003d10b},
    {0xc3d, 0x1003d6a9}, {0xc3e, 0x1003d815}, {0xc3f, 0x1003dadd}, {0xc40, 0x1003dd3f}, {0xc41, 0x10037b5f},
    {0xc42, 0x1003def8}, {0xc43, 0x1003e02d}, {0xc44, 0x1003e398}, {0xc45, 0x1003e5b6}, {0xc46, 0x1003e91b},
    {0xc47, 0x1003ea5c}, {0xc48, 0x1003eb70}, {0xc4a, 0x10039eed}, {0xc4b, 0x1003845d}, {0xc4c, 0x1003f4e6},
    {0xc4e, 0x1003ff17}, {0xc4f, 0x10040162}, {0xc53, 0x1003bfaf}, {0xc54, 0x1004030d}, {0xc55, 0x100404e7},
    {0xc56, 0x10040639}, {0xc57, 0x10040791}, {0xc59, 0x10040b7a}, {0xc5a, 0x1003c4a6}, {0xc5b, 0x10040caa},
    {0xc5c, 0x10041015}, {0xc5d, 0x1003c7e8}, {0xc5e, 0x100412e9}, {0xc5f, 0x1003d98d}, {0xc61, 0x100413b1},
    {0xc62, 0x10041cca}, {0xc64, 0x10042425}, {0xc65, 0x10042863}, {0xc66, 0x1004296a}, {0xc67, 0x10042a26},
    {0xc68, 0x1003f07d}, {0xc80, 0x1003f864}, {0xc82, 0x1003f9ca}, {0xc84, 0x1003fc25}, {0xcee, 0x1004678f},
};

/* the handlers that take (from, message) */
static const struct {
    uint16_t type;
    uint32_t addr;
} handlers2[] = {{0xc2a, 0x10038a0b}, {0xc2c, 0x100391e7}, {0xc2d, 0x1003987a}};

#define BUF() transfer_buf(I(uint32_t, 0x1816))
#define QUEUE_POS I(uint32_t, 0x1aed) /* the write position in the queue at iso+0x1ac7 */
#define QUEUE_AT() (IP(uint8_t *, 0x1ac7) + QUEUE_POS)
#define QUEUE_LOCK ((PlatMutex *)ORIG_PTR(0x1017bb68))

/* message `type` from player `from` (its id plus 1) to its handler: `msg`, or with none
 * the session's transfer buffer, read only for a handler that takes it. 0xc5a and 0xc5d
 * always get the transfer buffer. Returns 1 for a type without a handler, otherwise what
 * the handler returns (all of eax: 0x1004678f returns a byte) */
static uint32_t deliver(uint8_t *iso, int32_t from, uint32_t type, uint8_t *msg)
{
#define MSG() (msg && type != 0xc5a && type != 0xc5d ? msg : BUF())
    for (size_t i = 0; i < sizeof handlers / sizeof *handlers; i++)
        if (handlers[i].type == type) {
            uint8_t *m = MSG();
            return ((uint32_t(__cdecl *)(uint8_t *, int32_t, uint8_t *))FN(handlers[i].addr))(iso, from, m);
        }
    for (size_t i = 0; i < sizeof handlers2 / sizeof *handlers2; i++)
        if (handlers2[i].type == type) {
            uint8_t *m = MSG();
            return ((uint32_t(__cdecl *)(int32_t, uint8_t *))FN(handlers2[i].addr))(from, m);
        }
    switch (type) {
    case 0xbbc: /* map_note_exists, map_note_valid: the message's first dword */
    case 0xbbd: {
        uint32_t v = *(uint32_t *)MSG();
        return ((uint32_t(__cdecl *)(uint8_t *, int32_t, uint32_t))FN(type == 0xbbc ? 0x100324ba : 0x10032503))(
            iso, from, v);
    }
    case 0xc23: /* the host: a player asks for everything (IsoRequestAll) */
        if (!I(int32_t, 0x148) || !I(int32_t, 0x175))
            return 0;
        if (net_send_unit_info(iso, from, 0))
            return 1;
        return net_send_units_done(iso, from);
    case 0xc25: { /* the next unit, after the one in the message's first byte */
        uint32_t b = *MSG();
        if (net_send_unit_info(iso, from, b) || net_unit_info_none(iso, from, 0))
            return 1;
        return net_send_units_done(iso, from);
    }
    case 0xc27: { /* the stub returns 0, so this does nothing */
        uint32_t b = *MSG();
        if (!net_unit_info_none(iso, from, b))
            return 0;
        return net_send_units_done(iso, from);
    }
    case 0xc4d:
        return ((uint32_t(__cdecl *)(uint8_t *, int32_t))(void *)&net_send_c48)(iso, from);
    case 0xce4:
        if (!I(int32_t, 0x148) || !I(int32_t, 0x175))
            return 0;
        return net_send_host_stats(iso); /* (called with the sender too, which it never reads) */
    }
    return 1;
#undef MSG
}

/* 0x10043435: a message of the game from player `from` (its id plus 1), from the session's
 * transfer buffer, to its handler. Returns 0 outside a network game */
uint32_t __stdcall IsoReceiveMsg(uint8_t *iso, int32_t from, uint32_t type)
{
    g_iso_SET(iso);
    if (!iso || !I(int32_t, 0x175))
        return 0;
    return deliver(iso, from, type, NULL);
}

/* 0x100443d3: a queued message (its first dword the tick it is for) to its handler. A
 * message for a later tick waits (*done 0). The original means to test only types
 * 3000-3999, but its test is always true; every type waits. Returns 0 outside a network
 * game or when it waits */
uint32_t __stdcall net_deliver(uint8_t *iso, int32_t from, uint32_t type, uint8_t *msg, uint32_t *done)
{
    g_iso_SET(iso);
    *done = 1;
    if (!iso || !I(int32_t, 0x175))
        return 0;
    if (I(uint32_t, 0x17dd) < *(uint32_t *)msg) {
        *done = 0;
        return 0;
    }
    *done = 1;
    return deliver(iso, from, type, msg);
}

/* 0x10044f23: a message from the session, already written into the queue at its write
 * position + 6 (the type, then the message from +10), `len` bytes from the type on. Ticks
 * (0xc30), pings, 0xc60, 0xc32, 0xc33 and 0xc62 are handled at once; a system message, or
 * 7 (this player gone), goes to IsoReceiveSysMsg; 2 sets iso+0xd904 unless +0xd90f is set;
 * other types to 3000 are dropped. The rest stay queued: the entry gets the sender and its
 * length, and the position moves on, back to 0 near the end (0x20000). 0xc5d first calls
 * net_started. Returns what a handler returns, otherwise 1 (0 without the game state) */
uint32_t __stdcall net_queue_receive(uint8_t *iso, int32_t from, int32_t system, uint32_t type, int16_t len)
{
    g_iso_SET(iso);
    if (!iso)
        return 0;
    if (type == 0xc30)
        return (uint32_t)net_receive_ticks(iso, from, (TickMsg *)(QUEUE_AT() + 10));
    if (type == 0xc63)
        return net_receive_ping((uint32_t)(uintptr_t)iso, from, (const PingMsg *)(QUEUE_AT() + 10));
    if (system)
        return IsoReceiveSysMsg(g_iso, from, (int32_t)type);
    if (type == 7)
        return IsoReceiveSysMsg(g_iso, from, 0x31);
    if (type == 2 && !I(uint8_t, 0xd90f))
        I(uint32_t, 0xd904) = 1;
    if (type <= 0xbb8)
        return 1;
    if (type == 0xc60)
        return net_pause_request(g_iso, from, QUEUE_AT() + 10);
    if (type == 0xc32)
        return net_pause_reply(g_iso, from, QUEUE_AT() + 10);
    if (type == 0xc33)
        return net_pause_peer(g_iso, from, QUEUE_AT() + 10);
    if (type == 0xc62)
        return net_in_waiting(g_iso, from, QUEUE_AT() + 10);
    if (type == 0xc5d)
        net_started(g_iso, from, (const uint32_t *)(QUEUE_AT() + 10));
    if (I(int32_t, 0xd813)) { /* an empty locked section, kept */
        plat_mutex_lock(QUEUE_LOCK);
        plat_mutex_unlock(QUEUE_LOCK);
    }
    uint8_t *e = QUEUE_AT();
    P(int32_t, e, 0) = from;
    P(int16_t, e, 4) = (int16_t)(len + 6);
    if (I(int32_t, 0xd813))
        plat_mutex_lock(QUEUE_LOCK);
    QUEUE_POS += (uint32_t)(int32_t)P(int16_t, e, 4);
    if (QUEUE_POS + 0x200 > 0x20000)
        QUEUE_POS = 0;
    if (I(int32_t, 0xd813))
        plat_mutex_unlock(QUEUE_LOCK);
    return 1;
}

#define dp_receive ((int(__cdecl *)(uint32_t, int32_t *, int32_t *, void *, int32_t *))imp_DPReceiveMsgDirect) /* DPReceiveMsgDirect */
#define end_thread crt_endthreadex /* _endthreadex */

/* 0x10045ab0: the network thread. It waits for one of its three events (iso+0xd807), then
 * reads every waiting message into the queue (up to 0x200 bytes each) and hands it on.
 * When the game state is gone or iso+0xd803 is set, it closes its two events and ends */
uint32_t __stdcall IsoNetworkLoop(uint8_t *iso)
{
    g_iso_SET(iso);
#ifdef DOM_PTR32_WIDE
    /* (64-bit: the three 4-byte handle fields, widened for the wait) */
    PlatEvent net_events[3] = {IP(PlatEvent, 0xd807), IP(PlatEvent, 0xd80b), IP(PlatEvent, 0xd80f)};
#define NET_EVENTS net_events
#else
#define NET_EVENTS (&I(PlatEvent, 0xd807))
#endif
    for (;;) {
        if (!g_iso || (plat_event_wait_any(3, NET_EVENTS, PLAT_FOREVER), !g_iso) ||
            I(int32_t, 0xd803)) {
            /* (ours: not the player's event +0xd807, which belongs to the network module and
             * which it closes itself when it is freed: the original closed it here too, and on
             * Windows the module's second close of the handle only failed; ours is memory, and
             * the module may still signal it after this) */
            plat_event_close(IP(PlatEvent, 0xd80b));
            plat_event_close(IP(PlatEvent, 0xd80f));
            end_thread(1);
            return 1;
        }
        for (int more = 1; more;) {
            int32_t from = 0, system, len = 0x200;
            if (I(int32_t, 0xd813))
                plat_mutex_lock(QUEUE_LOCK);
            if (!IP(uint8_t *, 0x1ac7)) {
                if (I(int32_t, 0xd813))
                    plat_mutex_unlock(QUEUE_LOCK);
                break;
            }
            uint32_t *m = (uint32_t *)(QUEUE_AT() + 6);
            if (I(int32_t, 0xd813))
                plat_mutex_unlock(QUEUE_LOCK);
            more = dp_receive(I(uint32_t, 0x1816), &system, &from, m, &len);
            if (more)
                ((uint32_t(__stdcall *)(uint8_t *, int32_t, int32_t, uint32_t, int16_t))(void *)&net_queue_receive)(
                    iso, from, system, *m, (int16_t)len);
        }
    }
}
