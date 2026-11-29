/* The game logic, 0x1003ba11-0x1003bf32: chat messages: sending one to a player, and the
 * five lines shown on screen (0xc0 bytes each at +0xa22: the sender, the tick it shows from
 * and the tick it goes at, the text, the next line). Not reached by a test. */
#include "iso_core.h"
#include "intfwave.h"
#include "netchat.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define g_strcpy ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c70)
#define g_strcat ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c80)
#define g_strncpy ORIG(char *(__cdecl *)(char *, const char *, uint32_t), 0x100f5430)
#define LINE(i) (g_iso + 0xa22 + (int8_t)(i) * 0xc0)
#define LAST I(int8_t, 0x1abf)  /* the newest line */
#define FIRST I(int8_t, 0x1abe) /* the oldest line shown */
#define COUNT I(int8_t, 0x1ac0)

/* 0x1003baef: a chat message `m` (0xbc bytes: the tick, the text, whether to put the
 * sender's name +0x1b6d in front) from player `from` (its id plus 1) becomes the newest
 * of the five lines. It shows from the next tick for 10000 / +0xd863 ticks, or, when that
 * would end it no later than the line before, 500 / +0xd863 after that one; the oldest line
 * moves on when the ring is full. The text is put together in string +0xc34a. The local
 * player hears 0xc. 1 */
uint32_t __cdecl net_chat_add(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    I(int32_t, 0x28) = 1;
    int8_t prev = LAST;
    LAST = LAST == 4 ? 0 : (int8_t)(LAST + 1);
    if (FIRST < 0)
        FIRST = 0;
    if (COUNT == 5)
        FIRST = FIRST == 4 ? 0 : (int8_t)(FIRST + 1);
    else
        COUNT++;
    P(int16_t, LINE(LAST), 0) = (int16_t)(from - 1);
    char *text = (char *)RtGetString(I(void *, ISO_APP), I(uint32_t, 0xc34a));
    if (!P(int32_t, m, 0xb8)) {
        g_strcpy(text, (const char *)m + 4);
    } else {
        g_strncpy(text, (const char *)(g_iso + (from - 1) * ISO_PLAYER_SIZE + 0x1b6d), 0x10);
        text[0x10] = 0;
        g_strcat(text, (const char *)ORIG_PTR(0x10138618));
        g_strcat(text, (const char *)m + 4);
    }
    g_strcpy((char *)LINE(LAST) + 0xa, text);
    P(uint32_t, LINE(LAST), 2) = I(uint32_t, 0x17dd) + 1;
    P(uint32_t, LINE(LAST), 6) = I(uint32_t, 0x17dd) + 10000u / I(uint32_t, 0xd863);
    if (prev >= 0) {
        if (P(uint32_t, LINE(LAST), 6) <= P(uint32_t, LINE(prev), 6))
            P(uint32_t, LINE(LAST), 6) = P(uint32_t, LINE(prev), 6) + 500u / I(uint32_t, 0xd863);
        P(int16_t, LINE(prev), 0xbe) = LAST;
    }
    if (FIRST == LAST && prev >= 0)
        FIRST = P(int8_t, LINE(FIRST), 0xbe);
    if (FIRST < 0)
        FIRST = LAST;
    I(int32_t, 0x28) = 0;
    player_announce(I(uint32_t, 0x1b65), 0xc, 0);
    return 1;
}

/* 0x1003ba11: sends chat text `text` to player `to` (0xc36), or adds it at once when that
 * is the local player; `named` puts the sender's name in front. The text is copied into
 * the 0xb4-byte message without a length check, as in the original. */
uint32_t __cdecl net_chat_send(uint32_t to, const char *text, int32_t named)
{
    uint8_t m[0xbc];
    OutputDebugStringA((const char *)ORIG_PTR(0x101385d4));
    OutputDebugStringA(text);
    OutputDebugStringA((const char *)ORIG_PTR(0x101385e4));
    P(uint32_t, m, 0) = I(uint32_t, 0x17dd);
    g_strcpy((char *)m + 4, text);
    P(int32_t, m, 0xb8) = named;
    if (I(uint32_t, 0x1b65) == to) {
        net_chat_add(g_iso, (int32_t)to + 1, m);
        return 1;
    }
    return dp_send(I(uint32_t, 0x1816), to + 1, 1, 0xc36, m, sizeof m);
}
