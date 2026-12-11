/* The game logic, 0x10033be1-0x10034aef and 0x1003a42e-0x1003b137: in a network game, the
 * host's heartbeat. Each turn it tells the players how many ticks were counted since the last
 * one and for whom the game is waiting, and keeps track of which player it waits for (the one
 * with the least time left before it is dropped). Each player answers with the same message,
 * and the host measures the round trip. */
#include "iso_core.h"
#include "movement.h"
#include "mainloop.h"
#include "netticks.h"
#include "mappath.h"
#include "netleave.h"
#include "skirmish.h"
#include "imports.h"
#include "platform.h"

#define NET_LOCK ((PlatMutex *)ORIG_PTR(0x1017bc28))
#define dp_send ((uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t))imp_DPSendMsg)
#define net_clock ((uint32_t(__cdecl *)(void))(void *)&match_clock)

#define NET_SESSION I(uint32_t, 0x1816)
#define IS_HOST I(int32_t, 0x148)
#define THREADED I(int32_t, 0xd813)  /* the network thread runs: take the lock */
#define PAUSED I(uint8_t, 0x17e)
#define WAITING I(uint8_t, 0x180)     /* the game waits for a player */
#define STARTED I(uint8_t, 0xd90f)
#define WAIT_FOR I(uint8_t, 0xd916)   /* the player waited for */
#define TICKS I(uint32_t, 0xd887)     /* ticks counted since the last turn */
#define TURN_LEN I(uint32_t, 0xd863)
#define NETFLAGS(p) I(uint16_t, (p) * ISO_PLAYER_SIZE + 0x2fc7)
#define TIMEOUT(p) I(int16_t, (p) * ISO_PLAYER_SIZE + 0x2fc5)
#define ROUND_TRIP(p) I(uint32_t, (p) * ISO_PLAYER_SIZE + 0x2fbc) /* averaged */
#define LAST_TRIP(p) I(uint32_t, (p) * ISO_PLAYER_SIZE + 0x2fc0)
#define MISSED(p) I(uint8_t, (p) * ISO_PLAYER_SIZE + 0x2fc9) /* sends that failed in a row */
#define MSG_TICKS 0xc30

static void lock(void)
{
    if (THREADED)
        plat_mutex_lock(NET_LOCK);
}

static void unlock(void)
{
    if (THREADED)
        plat_mutex_unlock(NET_LOCK);
}

/* 0x10033be1: an empty turn to everyone, sent before the game starts. The original leaves
 * bytes 8-9 and 14-17 unset (whatever was on its stack); ours sends zeros there. */
uint32_t __cdecl net_send_first_turn(void)
{
    TickMsg m = {0};
    if (STARTED)
        return 0;
    lock();
    m.ticks = (uint32_t)-1;
    m.flags = 0x20;
    m.turn_len = (uint16_t)TURN_LEN;
    m.rate = (uint16_t)I(uint32_t, 0xd897);
    I(uint32_t, 0xd8cc) = 0;
    I(uint32_t, 0xd88f) = 0;
    unlock();
    return dp_send(NET_SESSION, 1, 1, MSG_TICKS, &m, sizeof m);
}

/* 0x10033cc8: the turn. On a player that is not the host it only notes that the turn came
 * (or starts waiting for the last player, the first time). */
uint32_t __cdecl net_send_ticks(void)
{
    TickMsg m;
    int32_t me = I(int32_t, ISO_LOCAL_PLAYER);
    if (!IS_HOST) {
        lock();
        if (!I(uint8_t, 0xd910) && !WAITING) {
            WAIT_FOR = (uint8_t)(I(uint32_t, 0x15c) - 1);
            WAITING = 1;
            I(uint32_t, 0xd918) = 0;
        } else {
            I(uint8_t, 0xd910) = 0;
        }
        I(uint32_t, 0xd873) = iso_time_ms();
        unlock();
        return 0;
    }
    uint32_t players_left = I(int32_t, 0x1b17) ? I(int32_t, 0x1b17) - 1 : 0;
    uint32_t now = net_clock();
    int other_wait = 0, behind = 0;
    lock();
    if (!STARTED) {
        unlock();
        return 0;
    }
    I(uint32_t, 0xd857) = TICKS / TURN_LEN + 1;
    I(uint32_t, 0xd85f) = TICKS;
    m.now = now;
    m.flags = PAUSED ? 1 : 0;
    uint32_t elapsed = now - I(uint32_t, 0xd8cc);
    if (I(uint32_t, 0xd8c7))
        I(uint32_t, 0xd8c7) += elapsed;
    if (I(uint32_t, 0xd8c7) && I(uint32_t, 0xd8c7) < now) {
        m.since = I(uint32_t, 0xd8c7);
        m.from = I(uint8_t, 0xd8cb);
    } else {
        m.from = (uint8_t)me;
        m.since = now;
    }
    /* the host's own state: on the first turn it starts counting itself as waiting */
    uint16_t own = NETFLAGS(me);
    if (I(int32_t, 0xd911)) {
        if (!(own & 1) && !(own >> 2 & 1) && !(own >> 3 & 1)) {
            I(uint8_t, me * ISO_PLAYER_SIZE + 0x2fc4)++;
            NETFLAGS(me) |= 1;
            TIMEOUT(me) = 0x2d;
            if (!WAITING)
                WAIT_FOR = (uint8_t)me;
        }
    } else if ((own & 1) && !(own >> 2 & 1)) {
        TIMEOUT(me) = 0;
        NETFLAGS(me) &= 0xfffe;
    }
    I(int32_t, 0xd911) = 1;
    /* the player to wait for: the one with the least time left */
    int16_t least = 0x2d;
    uint16_t w = NETFLAGS(WAIT_FOR);
    if ((w >> 3 & 1) || (!(w & 1) && !(w >> 2 & 1) && (w >> 1 & 1)))
        other_wait = 1;
    for (int32_t p = 0; p < I(int32_t, 0x1b1f); p++) {
        uint16_t f = NETFLAGS(p);
        if (me == p || !(f >> 9 & 1) || (f >> 3 & 1) || skirmish_runs(p)) /* (ours: computer players) */
            continue;
        if (!(f & 1) && (f >> 1 & 1) && !(f >> 2 & 1))
            continue;  /* answered this turn */
        behind = 1;
        if ((!WAITING || other_wait) && TIMEOUT(p) <= least) {
            WAIT_FOR = (uint8_t)p;
            least = TIMEOUT(p);
            I(int32_t, 0x1b09) = least;
        }
    }
    if (I(uint32_t, 0xd88b) < players_left || behind) {
        if (!WAITING) {
            WAITING = 1;
            I(uint32_t, 0xd918) = 0;
            m.flags |= 8;
        }
    } else if (WAITING) {
        WAITING = 0;
        m.flags |= 0x10;
    }
    m.wait_for = WAIT_FOR;
    if (PAUSED)
        m.flags |= 2;
    if (WAITING)
        m.flags |= 4;
    /* time owed when the turn came from another player and arrived late (only after the
     * first 10 seconds) */
    uint32_t grace = game_clock() < 10000 ? 0 : I(uint32_t, 0xd8ec);
    if (m.from == (uint32_t)me || I(int32_t, 0xd8a7) || I(int32_t, 0xd8ab) || I(int32_t, 0xd8b7) ||
        I(int32_t, 0xd8bb) || now <= m.since + grace)
        I(uint32_t, 0xd8c3) = 0;
    else
        I(uint32_t, 0xd8c3) = now - m.since;
    m.ticks = TICKS;
    I(uint32_t, 0xd88f) = m.now;
    if (!I(int32_t, 0xd8dc) || PAUSED || WAITING || I(int32_t, 0xd8b7)) {
        m.turn_len = (uint16_t)TURN_LEN;
        m.rate = (uint16_t)I(uint32_t, 0xd897);
    } else {
        /* a new turn length and rate, set from the next turn on */
        m.turn_len = (uint16_t)I(uint32_t, 0xd8e4);
        m.rate = (uint16_t)I(uint32_t, 0xd8e8);
        I(uint32_t, 0xd8e0) = now + m.ticks / 5;
        I(uint32_t, 0xd8d8) = 1;
        I(uint32_t, 0xd8dc) = 0;
    }
    I(uint32_t, 0xd88b) = 0;
    TICKS = 0;
    I(uint32_t, 0xd873) = iso_time_ms();
    I(uint32_t, 0xd8c7) = now;
    I(uint32_t, 0xd8cc) = now;
    I(uint8_t, 0xd8cb) = (uint8_t)me;
    unlock();
    m.sent_at = iso_time_ms();
    for (int32_t p = 0; p < I(int32_t, 0x1b1f); p++) {
        if (!(NETFLAGS(p) >> 9 & 1) || me == p || skirmish_runs(p))
            continue;
        uint16_t f = NETFLAGS(p);
        m.peer = LAST_TRIP(p);
        m.flags = (f >> 3 & 1) ? m.flags | 0x80 : m.flags & 0x7f;
        if ((f >> 1 & 1) && !(f >> 2 & 1) && !(f & 1))
            TIMEOUT(p) = 0x2d;
        NETFLAGS(p) &= 0xfffd;
        if (!dp_send(NET_SESSION, (uint32_t)p + 1, 1, MSG_TICKS, &m, sizeof m)) {
            MISSED(p)++;
            if (MISSED(p) > 4 && !(NETFLAGS(p) >> 3 & 1))
                net_player_dropped((uint32_t)p + 1);
        } else {
            MISSED(p) = 0;
        }
    }
    return 1;
}

/* time since `then` on the millisecond clock, as the original counts it across the wrap */
static uint32_t since(uint32_t now, uint32_t then) { return then > now ? 0xffffffff - then + now : now - then; }

/* 0x1003a42e: a turn message from player `from` (1-based). A player takes over the host's
 * figures, notes whom the game waits for, and sends the message back. The host takes the
 * answer to its last turn: the round trip, the ticks counted, whether that player now waits.
 * Before the start the host instead answers each empty turn with the round trip. */
int32_t __cdecl net_receive_ticks(uint8_t *iso, int32_t from, TickMsg *m)
{
    (void)iso;
    uint32_t now = (m->flags & 1) ? paused_clock() : game_clock();
    int32_t me = I(int32_t, ISO_LOCAL_PLAYER);
    if (!IS_HOST) {
        lock();
        if ((m->flags & 0x80) && STARTED) {
            unlock();
            return 0;
        }
        if ((m->flags & 0x20) && STARTED) {
            unlock();
            return 0;
        }
        I(uint8_t, 0xd910) = 1;
        I(uint32_t, 0xd857) = TURN_LEN ? m->ticks / TURN_LEN + 1 : m->ticks + 1;
        I(uint32_t, 0xd85f) = m->ticks;
        if (!(m->flags & 0x20)) {
            if ((m->flags & 8) || (m->flags & 4))
                WAIT_FOR = m->wait_for == (uint32_t)me ? (uint8_t)(I(uint32_t, 0x15c) - 1) : m->wait_for;
            if (!WAITING && (m->flags & 8) && !(NETFLAGS(me) & 1)) {
                WAITING = 1;
                I(uint32_t, 0xd918) = 0;
            } else if (WAITING && (m->flags & 0x10) && !I(int32_t, 0xd8ab)) {
                WAITING = 0;
            }
            if (!(m->flags & 4) && WAITING)
                WAITING = 0;
            uint32_t grace = game_clock() < 10000 ? 0 : I(uint32_t, 0xd8ec);
            if (I(int32_t, 0xd911) && STARTED) {
                m->flags |= 0x40;
                NETFLAGS(me) |= 1;
                TIMEOUT(me) = 0x2d;
            } else if (NETFLAGS(me) & 1) {
                m->flags &= 0xbf;
                NETFLAGS(me) &= 0xfffe;
            }
            I(int32_t, 0xd911) = 1;
            uint32_t due = (m->peer / 5 >> 1) + m->since;
            if (m->from == (uint32_t)me || !m->since || I(int32_t, 0xd8a7) || I(int32_t, 0xd8ab) || I(int32_t, 0xd8b7) ||
                I(int32_t, 0xd8bb) || now <= due + grace)
                I(uint32_t, 0xd8c3) = 0;
            else
                I(uint32_t, 0xd8c3) = now - due;
            m->since = now;
            if (m->flags & 0x20) {
                TURN_LEN = m->turn_len;
                I(uint32_t, 0xd897) = m->rate;
            } else {
                /* the original compares only the low byte of its own values */
                if (I(uint8_t, 0xd863) != m->turn_len) {
                    I(uint32_t, 0xd8d8) = 1;
                    I(uint32_t, 0xd8e4) = m->turn_len;
                    I(uint32_t, 0xd8e0) = m->now + m->ticks / 5;
                }
                if (I(uint8_t, 0xd897) != m->rate) {
                    I(uint32_t, 0xd8d8) = 1;
                    I(uint32_t, 0xd8e8) = m->rate;
                    I(uint32_t, 0xd8e0) = m->now + m->ticks / 5;
                }
            }
        } else if (!ROUND_TRIP(me)) {
            ROUND_TRIP(me) = m->ticks;
        } else {
            ROUND_TRIP(me) = (ROUND_TRIP(me) + m->ticks) >> 1;
        }
        I(int32_t, 0x15c) = from;
        I(uint32_t, 0xd88f) = m->now;
        uint32_t r = dp_send(NET_SESSION, (uint32_t)from, 1, MSG_TICKS, m, sizeof *m);
        unlock();
        return (int32_t)r;
    }
    uint32_t t = iso_time_ms();
    int32_t p = from - 1;
    if (NETFLAGS(p) >> 3 & 1)
        return 0;
    lock();
    uint32_t trip = since(t, m->sent_at);
    if ((m->flags & 0x20) && !STARTED) {
        if (m->ticks == (uint32_t)-1) {
            m->ticks = 0;
        } else {
            m->ticks = trip;
            if (TICKS < m->ticks)
                TICKS = m->ticks;
            I(uint32_t, 0xd857) = TURN_LEN ? TICKS / TURN_LEN + 1 : TICKS + 1;
            I(uint32_t, 0xd85f) = trip;
            ROUND_TRIP(p) = (ROUND_TRIP(p) + trip) >> 1;
        }
        m->turn_len = (uint16_t)TURN_LEN;
        m->rate = (uint16_t)I(uint32_t, 0xd897);
        m->sent_at = iso_time_ms();
        unlock();
        return (int32_t)dp_send(NET_SESSION, (uint32_t)from, 1, MSG_TICKS, m, sizeof *m);
    }
    if (I(uint32_t, 0xd88f) == m->now) {
        LAST_TRIP(p) = trip;
        if (TICKS < trip)
            TICKS = trip;
        m->since += now - m->now;
        if (!I(uint32_t, 0xd88b) || m->since < I(uint32_t, 0xd8c7)) {
            I(uint8_t, 0xd8cb) = (uint8_t)p;
            I(uint32_t, 0xd8c7) = m->since;
            I(uint32_t, 0xd8cc) = now;
        }
        I(uint32_t, 0xd88b)++;
        uint16_t f = NETFLAGS(p);
        if (m->flags & 0x40) {
            if (!(f & 1) && !(f >> 2 & 1) && !(f >> 3 & 1)) {
                I(uint8_t, p * ISO_PLAYER_SIZE + 0x2fc4)++;
                NETFLAGS(p) |= 1;
                TIMEOUT(p) = 0x2d;
                if (!WAITING)
                    WAIT_FOR = (uint8_t)p;
            }
        } else if ((f & 1) && !(f >> 2 & 1)) {
            TIMEOUT(p) = 0;
            NETFLAGS(p) &= 0xfffe;
        }
        NETFLAGS(p) |= 2;
    }
    unlock();
    return 0;
}
