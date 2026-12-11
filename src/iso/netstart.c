/* The game logic, 0x1003c277-0x1003ca26: starting a network match. The host hands out the
 * start positions; every player says when it is ready; once all are, the host tells them to
 * start, and each fades in at its start position. */
#include "iso_core.h"
#include "netflags.h"
#include "status.h"
#include "netstart.h"
#include "startpos.h"
#include "playerset.h"
#include "vision.h"
#include "skirmish.h"
#include "imports.h"
#include "platform.h"

#define NET_LOCK ((PlatMutex *)ORIG_PTR(0x1017bc28))
#define PAUSE_LOCK ((PlatMutex *)ORIG_PTR(0x1017bcc0))
#define dp_send ((uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t))imp_DPSendMsg)
#define dp_max_buf_len ((uint32_t(__cdecl *)(uint32_t))imp_DPGetMaxBufLen)
#define dp_num_players ((uint32_t(__cdecl *)(uint32_t))imp_DPGetNumPlayers)
#define fade_out ((void(__cdecl *)(void *, int))imp_RtFadeOut)   /* RtFadeOut */
#define run_msg ((int(__cdecl *)(void *, void *))imp_RtRunMsg)  /* RtRunMsg */

#define NET_SESSION I(uint32_t, 0x1816)
#define IS_HOST I(int32_t, 0x148)
#define THREADED I(int32_t, 0xd813)
#define READY_COUNT I(int32_t, 0x1b1b)
#define START_X(p) I(int32_t, (p) * ISO_PLAYER_SIZE + 0x2dc3)
#define START_Y(p) I(int32_t, (p) * ISO_PLAYER_SIZE + 0x2dc7)
#define NETFLAGS(p) I(uint16_t, (p) * ISO_PLAYER_SIZE + 0x2fc7)
#define MSG_START_POSITIONS 0xc37
#define MSG_READY 0xc5a
#define MSG_START 0xc5d

/* 0x1003c277: the host sends the start positions (53 bytes, the tick first) to everyone */
uint32_t __cdecl net_send_start_positions(uint32_t *msg)
{
    dp_max_buf_len(NET_SESSION);  /* only for the debug print */
    *msg = I(uint32_t, 0x17dd);
    return dp_send(NET_SESSION, 0, 1, MSG_START_POSITIONS, msg, 0x35);
}

/* 0x1003c2fc: the start positions arrive: for each player a 6-byte entry from byte 5 on,
 * x and y (shorts) and the player's number */
uint32_t __cdecl net_receive_start_positions(uint8_t *iso, int32_t from, const uint8_t *msg)
{
    uint32_t n = dp_num_players(NET_SESSION);
    I(int32_t, 0x15c) = from;
    for (int32_t i = 0; i < (int32_t)n; i++) {
        const uint8_t *e = msg + i * 6;
        START_X(e[10]) = P(int16_t, e, 5);
        START_Y(e[10]) = P(int16_t, e, 7);
    }
    IsoPlaceEggStartsRemote(iso, (void *)msg);
    return 1;
}

/* 0x1003c3ef: this player is ready: a player tells the host, the host (or a game with one
 * player) counts itself */
uint32_t __cdecl net_send_ready(void)
{
    uint32_t r = 1, msg = 0;
    I(uint8_t, 0xd90e) = 1;
    if (!IS_HOST && dp_num_players(NET_SESSION) > 1)
        r = dp_send(NET_SESSION, 0, 1, MSG_READY, &msg, 4);
    else
        net_receive_ready(g_iso, I(int32_t, ISO_LOCAL_PLAYER), &msg);
    return r;
}

/* 0x1003c4a6: on the host, a player (0-based) is ready. When all are, it sends the start
 * with the network delay and starts itself. */
uint32_t __cdecl net_receive_ready(uint8_t *iso, int32_t player, const uint32_t *msg)
{
    uint32_t start[2];
    (void)msg;
    g_iso_SET(iso);
    if (!IS_HOST)
        return 1;
    READY_COUNT++;
    dp_num_players(NET_SESSION);  /* only for the debug print */
    NETFLAGS(player) |= 0x80;
    if (dp_num_players(NET_SESSION) - (uint32_t)skirmish_computers() != (uint32_t)READY_COUNT) /* (ours) */
        return 1;
    start[0] = 0;
    start[1] = (uint32_t)net_delay();
    dp_send(NET_SESSION, 0, 1, MSG_START, start, 8);
    return net_start(iso, I(int32_t, ISO_LOCAL_PLAYER) + 1, start);
}

/* 0x1003c5e6: on a player, the match has started on the host: not paused, and the clock
 * set back by the round trip */
uint32_t __cdecl net_started(uint8_t *iso, int32_t from, const uint32_t *msg)
{
    (void)from;
    (void)msg;
    g_iso_SET(iso);
    I(uint8_t, 0xd90f) = 1;
    I(uint32_t, 0xd88b) = dp_num_players(NET_SESSION);
    READY_COUNT = (int32_t)I(uint32_t, 0xd88b);
    if (THREADED)
        plat_mutex_lock(PAUSE_LOCK);
    I(uint8_t, 0x17e) = 0;
    if (I(uint8_t, 0x181))
        I(uint8_t, 0x181) = 0;
    if (THREADED)
        plat_mutex_unlock(PAUSE_LOCK);
    if (!IS_HOST) {
        if (THREADED)
            plat_mutex_lock(NET_LOCK);
        uint32_t clock = I(uint32_t, 0xd7fb);
        uint32_t trip = I(uint32_t, I(int32_t, ISO_LOCAL_PLAYER) * ISO_PLAYER_SIZE + 0x2fbc);
        /* across the wrap the original counts as if from 0xffffffff */
        I(uint32_t, 0xd7fb) = clock - trip > clock ? clock - (trip - (0xffffffff - clock)) : clock - trip;
        if (THREADED)
            plat_mutex_unlock(NET_LOCK);
    }
    return 1;
}

/* 0x1003c7e8: the match starts here: the screen fades, the engine gets the start message,
 * the area around this player's start is revealed and the view goes there. With fewer than
 * two players left the game ends. */
uint32_t __cdecl net_start(uint8_t *iso, int32_t from, const uint32_t *msg)
{
    uint8_t rec[0x22];
    (void)from;
    (void)msg;
    g_iso_SET(iso);
    dp_num_players(NET_SESSION);  /* only for the debug print */
    fade_out(IP(void *, ISO_APP), 0);
    if (IS_HOST) {
        I(uint32_t, 0xd873) = iso_time_ms();
        I(uint8_t, 0x17e) = 0;
    }
    for (int i = 0; i < (int)sizeof rec; i++)
        rec[i] = 0;
    P(uint32_t, rec, 2) = I(uint32_t, 0x1add);
    rec[9] = 0;
    run_msg(IP(void *, ISO_APP), rec);
    int32_t me = I(int32_t, ISO_LOCAL_PLAYER);
    iso_reveal(START_X(me), START_Y(me), (uint32_t)me, 8, 0xffffffff, 0, 0);
    view_scroll_to(START_X(me), START_Y(me));
    I(uint8_t, 0xd90f) = 1;
    I(uint32_t, 0xd88b) = dp_num_players(NET_SESSION);
    READY_COUNT = (int32_t)I(uint32_t, 0xd88b);
    if (READY_COUNT < 2)
        game_over(1, 0);
    return 1;
}
