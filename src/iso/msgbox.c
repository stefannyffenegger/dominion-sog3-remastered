/* The game logic: message boxes (0x1005c515), the CD check and its timers (0x1005c252,
 * 0x1005c137, 0x1005c1a8), doubling backslashes (0x1005c073), preloading the units' sprites
 * (0x1005a631). Not reached by a test. */
#include "iso_core.h"
#include "events.h"
#include "misc.h"
#include "netexports.h"
#include "msgbox.h"

#define show_gdi ORIG(void(__cdecl *)(void *), 0x100f4a24)    /* RtShowGDISurface */
#define restore_gdi ORIG(void(__cdecl *)(void *), 0x100f4a1e) /* RtRestoreFromGDISurface */
#define g_strcpy ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c70)
#define g_strlen ORIG(uint32_t(__cdecl *)(const char *), 0x100f5750)
#define g_rand ORIG(int(__cdecl *)(void), 0x100f4d80)

/* 0x1005c515: a task-modal Windows message box over the game's window (+0xd7c3), with the
 * screen handed to GDI meanwhile; in a network game the player counts as away. Its answer */
int32_t __cdecl message_box(int32_t unused, const char *text, const char *title, uint32_t flags)
{
    (void)unused;
    if (I(int32_t, 0x175))
        IsoTaskSwitchC(g_iso, 1);
    show_gdi(I(void *, ISO_APP));
    int32_t r = MessageBoxA(I(HWND, 0xd7c3), text, title, flags | 0x2000);
    restore_gdi(I(void *, ISO_APP));
    if (I(int32_t, 0x175))
        IsoTaskSwitchC(g_iso, 0);
    return r;
}

/* 0x1005c073: every backslash in `s` doubled (counting with bytes, as the original) */
void __cdecl escape_backslashes(char *s)
{
    char buf[0x104];
    uint8_t out = 0, n = (uint8_t)(g_strlen(s) + 1);
    for (uint8_t i = 0; i < n; i++) {
        buf[out] = s[i];
        if (buf[out] == '\\')
            buf[++out] = '\\';
        out++;
    }
    g_strcpy(s, buf);
}

/* 0x1005c252 (exported): the CD check, switched off in this release: it always passes (1).
 * Unless the check is off altogether (+0x170) it still draws one random number (the rest
 * of the check was taken out, leaving the draw), and with `handler` its script handler is
 * told (an empty message to that handler). */
int32_t __cdecl IsoCheckForCDC(uint8_t *iso, int32_t net, int32_t side, int32_t handler, int32_t unused)
{
    (void)net;
    (void)side;
    (void)unused;
    g_iso = iso;
    uint8_t m[0x22] = {0};
    if (!I(int32_t, 0x170))
        g_rand();
    if (handler) {
        P(int32_t, m, 2) = handler;
        RtRunMsg(I(void *, ISO_APP), m);
    }
    return 1;
}

/* 0x1005c137 (a timer's callback): the CD is checked (`IsoCheckForCDC`); without it the
 * game ends soon (timer 0x29a, 0x40 ticks on, game_over_timer) */
void __cdecl cd_check_later(uint32_t unused, int32_t side, int32_t net)
{
    (void)unused;
    if (!IsoCheckForCDC(g_iso, net, side, 0, 0)) {
        int32_t args[3] = {0, 0, 0};
        timer_set(0x29a, I(int32_t, 0x17dd) + 0x40, 0, ORIG_PTR(0x100562c2), args);
    }
}

/* 0x1005c1a8: unless the CD check is off (+0x170), it is set for a random time 1-320
 * ticks on (timer 0x14d, `cd_check_later` with `a`, the local player's side and whether
 * it is a network game). 1 */
int32_t __cdecl cd_check_schedule(uint32_t a)
{
    int32_t args[3] = {(int32_t)a, I(uint8_t, I(int32_t, 0x1b65) * ISO_PLAYER_SIZE + 0x1b9f), I(int32_t, 0x175)};
    if (!I(int32_t, 0x170))
        timer_set(0x14d, I(int32_t, 0x17dd) + g_rand() % 0x140 + 1, 0, ORIG_PTR(0x1005c137), args);
    return 1;
}

/* 0x1005a631 (exported): every player's unit sprites are loaded (`player_preload_units`). 1 */
int32_t __cdecl IsoPreloadUnitsC(uint8_t *iso)
{
    g_iso = iso;
    for (int32_t p = 0; p < 8; p++)
        player_preload_units(p);
    return 1;
}

/* 0x10060d1c (exported): the 16-bit Windows exit procedure, left in: 1 */
int32_t __cdecl WEPC(void) { return 1; }
