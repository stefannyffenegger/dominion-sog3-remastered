/* The game logic, 0x1003b2c6-0x1003b986: pausing and resuming a network game. A player
 * asks the host (0xc60), the host answers everyone with the tick to do it at (0xc32);
 * 0xc33 is the same between the other players. m+4 is 1 to pause, 0 to resume; +0x179
 * is the player who paused. Not reached by a test. */
#include "iso_core.h"
#include "mainloop.h"
#include "netpause.h"
#include "netflags.h"
#include "movement.h"
#include "imports.h"

#define dp_send ((uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t))imp_DPSendMsg)
#define net_delay_ticks ((int32_t(__cdecl *)(void))(void *)&net_delay)
#define clock_resume ((uint32_t(__cdecl *)(void))(void *)&paused_clock)
#define CS_PAUSE ((LPCRITICAL_SECTION)ORIG_PTR(0x1017bcc0))
#define CS_NET ((LPCRITICAL_SECTION)ORIG_PTR(0x1017bc28))
#define LOCKS I(int32_t, 0xd813)

/* the pause (`pause`) or resume at tick `t` is due: +0xd8af/+0xd8b7 or +0xd8b3/+0xd8bb */
static void due(int pause, uint32_t t)
{
    if (!pause) {
        I(uint32_t, 0xd8b3) = t;
        I(int32_t, 0xd8bb) = 1;
    } else {
        I(uint32_t, 0xd8af) = t;
        I(int32_t, 0xd8b7) = 1;
    }
}

/* 0x1003b2c6 (0xc60, at the host): a player asks to pause or resume. Ignored while one is
 * already due (or the game is not running with locks, +0x164/+0xd813: 0), and a resume
 * from a player other than the one who paused. Otherwise the host sets it for a tick a
 * network delay ahead (from the game clock to pause; to resume, from the clock 0x1008ce4e
 * unless a pause is still due, then from 0) and tells everyone (0xc32: the tick, pause,
 * the player). 0 when this is not the host. (The original does not set g_iso here.) */
uint32_t __cdecl net_pause_request(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    if (!I(int32_t, 0x148))
        return 0;
    if (I(int32_t, 0x164) || !LOCKS)
        return 0;
    uint8_t pause = m[4];
    if ((I(int32_t, 0xd8b7) && pause) || (I(int32_t, 0xd8bb) && !pause))
        return 1;
    if (!pause && I(int32_t, 0x179) != from - 1)
        return 1;
    uint8_t r[6];
    uint32_t t = pause ? game_clock() : (I(int32_t, 0xd8b7) ? 0 : clock_resume());
    t += (uint32_t)net_delay_ticks();
    P(uint32_t, r, 0) = t;
    r[4] = pause;
    r[5] = (uint8_t)(from - 1);
    I(int32_t, 0x179) = from - 1;
    if (LOCKS)
        EnterCriticalSection(CS_PAUSE);
    due(pause, t);
    if (LOCKS)
        LeaveCriticalSection(CS_PAUSE);
    return dp_send(I(uint32_t, 0x1816), 0, 1, 0xc32, r, 6);
}

/* 0x1003b4fb (0xc32): the host's answer: unless that pause (or resume) is already due,
 * or this machine's own state (+0x17e paused) already matches, it is set for the tick
 * given, and the pausing player is kept. 1 */
uint32_t __cdecl net_pause_reply(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    uint8_t pause = m[4];
    int ok_pause = !pause || (!I(uint8_t, 0x17e) && !I(int32_t, 0xd8b7)) || I(int32_t, 0xd8bb);
    int ok_resume = pause || (I(uint8_t, 0x17e) && !I(int32_t, 0xd8bb)) || I(int32_t, 0xd8b7);
    if (ok_pause && ok_resume) {
        if (LOCKS)
            EnterCriticalSection(CS_PAUSE);
        I(uint32_t, 0x179) = m[5];
        due(pause, P(uint32_t, m, 0));
        if (LOCKS)
            LeaveCriticalSection(CS_PAUSE);
    }
    return 1;
}

/* 0x1003b7fe (0xc33, not at the host): the same with the second set of fields
 * (+0x180, +0xd89f/+0xd8a7 to pause, +0xd8a3/+0xd8ab to resume). The original takes the
 * network lock (0x1017bc28) here and never lets it go; kept, see HIDDEN_AND_UNUSED.md.
 * 0 at the host, else 1 */
uint32_t __cdecl net_pause_peer(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    if (I(int32_t, 0x148))
        return 0;
    uint8_t pause = m[4];
    int ok_pause = !pause || (!I(uint8_t, 0x180) && !I(int32_t, 0xd8a7)) || I(int32_t, 0xd8ab);
    int ok_resume = pause || (I(uint8_t, 0x180) && !I(int32_t, 0xd8ab)) || I(int32_t, 0xd8a7);
    if (ok_pause && ok_resume) {
        if (LOCKS)
            EnterCriticalSection(CS_NET);
        if (!pause) {
            I(uint32_t, 0xd8a3) = P(uint32_t, m, 0);
            I(int32_t, 0xd8ab) = 1;
        } else {
            I(uint32_t, 0xd89f) = P(uint32_t, m, 0);
            I(int32_t, 0xd8a7) = 1;
        }
    }
    return 1;
}
