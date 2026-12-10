/* The game logic, 0x1005878b-0x10058a73: a message in the middle of the screen. Not
 * reached by a test. */
#include "iso_core.h"
#include "events.h"
#include "centretext.h"
#include "crt.h"
#include "imports.h"
#include "dispexp.h"

#define HSL IP(void *, 0x181e)
#define BF_BlastText ((int(__cdecl *)(void *, void *, uint32_t, void *, int, int, const char *, int))imp_BF_BlastText)
#define set_scrollable ((void(__stdcall *)(void *, void *, int32_t))imp_SpriteSetScrollable) /* SpriteSetScrollable */
#define g_strcpy crt_strcpy

/* 0x100589a9 (a timer's callback): the message sprites (+0xd9b6, +0xd9c2) are emptied and
 * hidden, and their flags (+0xd9aa, +0xd9ae) cleared */
void __cdecl hide_text(void)
{
    if (IP(void *, 0xd9b6)) {
        SpriteEmptyQueue(HSL, IP(void *, 0xd9b6));
        SpriteHide(HSL, IP(void *, 0xd9b6), 1);
    }
    I(int32_t, 0xd9aa) = 0;
    if (IP(void *, 0xd9c2)) {
        SpriteEmptyQueue(HSL, IP(void *, 0xd9c2));
        SpriteHide(HSL, IP(void *, 0xd9c2), 1);
    }
    I(int32_t, 0xd9ae) = 0;
}

/* 0x1005878b: `text` drawn into the message sprite (+0xd9b6, its picture +0xd9ba) centred
 * on the view and shown; with `timed` it goes after 2000 ms, and a timer (0xf0, 0xa0 ticks
 * on) hides it (`hide_text`). The text is kept in string +0xc34a. (The original hands the
 * game's application handle, not the sprite list, to SpriteSetScrollable; kept.) */
void __cdecl show_text(const char *text, int32_t timed)
{
    char *s = (char *)RtGetString(IP(void *, ISO_APP), I(uint32_t, 0xc34a));
    if (!s)
        return;
    g_strcpy(s, text);
    RtDib *dib = PTR32_AT(RtDib *, RtGetResource(IP(void *, ISO_APP), I(uint32_t, 0xd9ba)), 0);
    if (!dib)
        return;
    G(int32_t, 0x1015727c) = (int32_t)((dib->pitch >> 1) - (uint32_t)(I(int32_t, 0xd70e) >> 1)) + 2;
    G(int32_t, 0x10157280) = (int32_t)((dib->height >> 1) - (uint32_t)(I(int32_t, 0xd722) >> 1)) - iso_free_shift();
    void *spr = IP(void *, 0xd9b6);
    set_scrollable(IP(void *, ISO_APP), spr, 0);
    SpriteSetPosition(HSL, spr, G(int32_t, 0x1015727c), G(int32_t, 0x10157280), 0);
    memset(PTR32_GET(uint8_t *, dib->bits), 0, dib->pitch * dib->height);
    BF_BlastText(IP(void *, 0x1812), dib, I(uint32_t, 0xd9a6), ORIG_PTR(0x101418d8), 0, 0, s, 0);
    SpriteEmptyQueue(HSL, spr);
    if (timed) {
        G(int32_t, 0x1015734c) = 2000;
        SpritePostMessage(HSL, spr, 2, (const uint32_t *)ORIG_PTR(0x10157348));
    }
    G(uint32_t, 0x101572c4) = 0;
    G(uint32_t, 0x101572c8) = 0;
    G(uint32_t, 0x101572cc) = 0;
    SpritePostMessage(HSL, spr, 4, (const uint32_t *)ORIG_PTR(0x101572c0));
    I(int32_t, 0xd9aa) = 1;
    int32_t args[3] = {0, 0, 0}; /* (unset in the original) */
    timer_set(0xf0, I(int32_t, 0x17dd) + 0xa0, 0, FN(0x100589a9), args); /* hide_text, as the original stores it */
}
