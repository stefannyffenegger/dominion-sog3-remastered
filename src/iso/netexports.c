/* The game logic: small exported calls about the network game (0x10042bf3-0x10047f9f,
 * spread out). Not reached by a test. */
#include "iso_core.h"
#include "scoretable.h"
#include "netexports.h"
#include "netchat.h"
#include "movement.h"
#include "imports.h"
#include "platform.h"
#include "strfmt.h"
#include "dispexp.h"

#define dp_send ((uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t))imp_DPSendMsg)
#define dp_player_event ((PlatEvent(__cdecl *)(uint32_t))imp_DPGetPlayerEvent) /* DPGetPlayerEvent */
#define CS(a) ((PlatMutex *)ORIG_PTR(a))
#define BF_BlastText ((int(__cdecl *)(void *, void *, uint32_t, void *, int, int, const char *, int))imp_BF_BlastText)
#define HSL IP(void *, 0x181e)
#define STATS_IN G(uint8_t, 0x1017bcbc) /* players whose statistics came */

/* 0x10042bf3: the host's .ini settings were never loaded here; does nothing */
void __stdcall IsoLoadHostIniSettingsC(uint8_t *iso) { g_iso_SET(iso); }

/* 0x10042c0d: puts the host's settings (+0x138, +0xd8ec, +0xd89b: what message 0xbbe
 * carries) together and never sends them; does nothing */
void __stdcall IsoSendHostIniSettingsC(uint8_t *iso) { g_iso_SET(iso); }

/* 0x10042e7e: a player who is not the host asks for everything (0xc23, empty), keeping
 * `handler` (+0x1add) for the answer; 0 at the host or outside a network game */
uint32_t __stdcall IsoRequestAllC(uint8_t *iso, uint32_t handler)
{
    g_iso_SET(iso);
    if (I(int32_t, 0x148) || !I(int32_t, 0x175))
        return 0;
    I(uint32_t, 0x1add) = handler;
    return dp_send(I(uint32_t, 0x1816), 0, 1, 0xc23, 0, 0);
}

/* 0x100452bb: does nothing; 0 */
int32_t __stdcall IsoSetClockDelayC(uint8_t *iso)
{
    g_iso_SET(iso);
    return 0;
}

/* 0x100465a7: the host's statistics go out (`net_send_host_stats`); 1 */
int32_t __stdcall IsoRequestHostStatsC(uint8_t *iso, int32_t unused)
{
    (void)unused;
    g_iso_SET(iso);
    net_send_host_stats(iso);
    return 1;
}

/* 0x100468b2: arms the deliberate crash (+0xe020; the next network message check copies
 * through a null pointer) */
void __stdcall IsoKaboomC(uint8_t *iso)
{
    g_iso_SET(iso);
    I(int32_t, 0xe020) = 1;
}

/* 0x10047f9f: whether the local player is out (flag bit 8 or 3 at +0x2fc7) */
int32_t __stdcall IsoPlayerIsDeadC(uint8_t *iso)
{
    g_iso_SET(iso);
    uint16_t f = I(uint16_t, I(int32_t, 0x1b65) * ISO_PLAYER_SIZE + 0x2fc7);
    return (f >> 8 & 1) || (f >> 3 & 1);
}

/* the statistics block of a player (+0x2e05: five 0x54-byte parts, then 10 bytes) */
static void stats_copy(uint8_t *to, const uint8_t *from)
{
    for (int i = 0; i < 5; i++)
        memcpy(to + i * 0x54, from + i * 0x54, 0x54);
    memcpy(to + 0x1ac, from + 0x1ac, 10);
}

/* 0x10046605: the host brings the statistics up to date (0x1007f46e) and sends every
 * player's block (0xcee, 0x1bc bytes: 0, the player, the block). 1 */
uint32_t __cdecl net_send_host_stats(uint8_t *iso)
{
    g_iso_SET(iso);
    if (!I(int32_t, 0x148))
        return 1;
    stats_update(0);
    for (int p = 0; p < 8; p++) {
        uint8_t m[0x1bc] = {0};
        m[4] = (uint8_t)p;
        stats_copy(m + 5, g_iso + p * ISO_PLAYER_SIZE + 0x2e05);
        dp_send(I(uint32_t, 0x1816), 0, 1, 0xcee, m, sizeof m);
    }
    return 1;
}

/* 0x1004678f (0xcee): a player's statistics block from the host; 1 once all 8 came */
uint32_t __cdecl net_in_host_stats(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso_SET(iso);
    STATS_IN++;
    stats_copy(g_iso + (int8_t)m[4] * ISO_PLAYER_SIZE + 0x2e05, m + 5);
    return STATS_IN == 8;
}

/* 0x100422eb: the host announces once (+0x2fc7 bit 4) that `player` is out (0xc64: the
 * tick, the player, two bytes); 0 elsewhere or the second time */
uint32_t __cdecl net_send_player_out(uint8_t player, uint8_t a, uint8_t b)
{
    if (!I(int32_t, 0x148))
        return 0;
    uint16_t *f = &I(uint16_t, player * ISO_PLAYER_SIZE + 0x2fc7);
    if (*f >> 4 & 1)
        return 0;
    *f |= 0x10;
    uint8_t m[7];
    P(uint32_t, m, 0) = I(uint32_t, 0x17dd);
    m[4] = player;
    m[5] = a;
    m[6] = b;
    return dp_send(I(uint32_t, 0x1816), 0, 1, 0xc64, m, sizeof m);
}

/* 0x10045961 (exported): the network thread (+0xd813) is told to stop (+0xd803, its
 * event +0xd80f and the session's) and waited for, the receive queue (+0x1ac7) is freed
 * and the five network locks are deleted; +0xd867 clears */
void __stdcall IsoStopNetProcessC(uint8_t *iso)
{
    g_iso_SET(iso);
    uint32_t code;
    I(int32_t, 0xd867) = 0;
    if (!I(int32_t, 0xd813))
        return;
    I(int32_t, 0xd803) = 1;
    plat_event_set(IP(PlatEvent, 0xd80f));
    plat_event_set(dp_player_event(I(uint32_t, 0x1816)));
    while (!plat_thread_exit_code(IP(PlatThread, 0xd813), &code)) /* spins, as the original does */
        ;
    plat_thread_close(IP(PlatThread, 0xd813));
    I(int32_t, 0xd813) = 0;
    if (IP(void *, 0x1ac7)) {
        winfree(IP(void *, 0x1ac7));
        IP_SET(void *, 0x1ac7, 0);
    }
    plat_mutex_destroy(CS(0x1017bc28));
    plat_mutex_destroy(CS(0x1017bcc0));
    plat_mutex_destroy(CS(0x1017c788));
    plat_mutex_destroy(CS(0x1017bb68));
    plat_mutex_destroy(CS(0x1017bcd8));
}

/* 0x10045f78 (exported): unless the local player is out or gone, chat text `text_id` (a
 * string resource) goes to every player in the match and not gone, or with `allies` only
 * to the local player's allies (+0x1ba0), with the sender's name */
void __stdcall IsoSendChatC(uint8_t *iso, int32_t allies, uint32_t text_id)
{
    g_iso_SET(iso);
    uint16_t me = I(uint16_t, I(int32_t, 0x1b65) * ISO_PLAYER_SIZE + 0x2fc7);
    if ((me >> 8 & 1) || (me >> 3 & 1))
        return;
    const char *text = RtGetString(IP(void *, ISO_APP), text_id);
    int32_t n = I(int32_t, 0x1b1f);
    for (int32_t p = 0; p < n; p++) {
        uint16_t f = I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7);
        int ally = (1u << (p & 0x1f)) & I(uint8_t, I(int32_t, 0x1b65) * ISO_PLAYER_SIZE + 0x1ba0);
        if ((!allies || ally) && (f >> 9 & 1) && !(f >> 3 & 1))
            net_chat_send((uint32_t)p, text, 1);
    }
}

/* the window's script message (kind 1, `open`) to its handler +0x1b0d */
static void window_msg(uint32_t open)
{
    uint8_t m[0x22] = {0};
    P(uint32_t, m, 2) = I(uint32_t, 0x1b0d);
    m[9] = 1;
    P(uint32_t, m, 0xa) = open;
    RtRunMsg(IP(void *, ISO_APP), m);
}

/* 0x10046d25 (exported): the "Reconnecting to" window (sprites +0x1af5 and +0x1af9,
 * loaded the first time). `how` 0 opens it for `player` with `seconds` (+0x1b05/+0x1b09) at
 * levels 0x6176/0x6177, 1 closes it (and unloads the sprites), 2 draws its text again: the
 * player's name, the seconds and, at the host, "(Press [ESC] to disconnect player)" */
void __stdcall IsoNetWindowC(uint8_t *iso, int32_t how, int32_t player, int32_t seconds)
{
    g_iso_SET(iso);
    if (!I(uint32_t, 0x1af5) || !I(uint32_t, 0x1af9))
        return;
    if (!I(int32_t, 0x1af1)) {
        RtLoad(IP(void *, ISO_APP), I(uint32_t, 0x1af5));
        RtLoad(IP(void *, ISO_APP), I(uint32_t, 0x1af9));
        IP_SET(void *, 0x1afd, PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), I(uint32_t, 0x1af5)), 1));
        IP_SET(void *, 0x1b01, PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), I(uint32_t, 0x1af9)), 1));
    }
    if (!IP(void *, 0x1afd) || !IP(void *, 0x1b01))
        return;
    if (how == 0) {
        I(int32_t, 0x1af1) = 1;
        I(int32_t, 0x1b05) = player;
        I(int32_t, 0x1b09) = seconds;
        SpriteSetPosition(HSL, IP(void *, 0x1afd), 0, 0, 0);
        SpriteSetPosition(HSL, IP(void *, 0x1b01), 0, 0, 0);
        SpriteSetLevel(HSL, IP(void *, 0x1afd), 0x6176);
        SpriteSetLevel(HSL, IP(void *, 0x1b01), 0x6177);
        SpriteShow(HSL, IP(void *, 0x1afd), 0, 1);
        SpriteShow(HSL, IP(void *, 0x1b01), 0, 1);
        window_msg(1);
    } else if (how == 1) {
        SpriteHide(HSL, IP(void *, 0x1afd), 1);
        SpriteHide(HSL, IP(void *, 0x1b01), 1);
        RtUnload(IP(void *, ISO_APP), I(uint32_t, 0x1af5));
        RtUnload(IP(void *, ISO_APP), I(uint32_t, 0x1af9));
        I(int32_t, 0x1af1) = 0;
        I(int32_t, 0x1b05) = -1;
        I(int32_t, 0x1b09) = -1;
        IP_SET(void *, 0x1afd, 0);
        IP_SET(void *, 0x1b01, 0);
        window_msg(0);
    } else if (how == 2) {
        uint8_t *dib = PTR32_AT(uint8_t *, RtGetResource(IP(void *, ISO_APP), I(uint32_t, 0x1af9) + 1), 0);
        if (!dib)
            return;
        char line[80];
        memset(PP(void *, dib, 0x20), 0, (size_t)(P(int32_t, dib, 8) * P(int32_t, dib, 0xc)));
        int32_t y = (int32_t)(P(uint32_t, dib, 0xc) / 5);
        void *map = ORIG_PTR(0x101418d8);
        str_printf(line, (const char *)ORIG_PTR(0x10139d2c), (const char *)(g_iso + I(int32_t, 0x1b05) * ISO_PLAYER_SIZE + 0x1b6d));
        BF_BlastText(IP(void *, 0x1812), dib, I(uint32_t, 0xd9a6), map, -1, y, line, 0);
        str_printf(line, (const char *)ORIG_PTR(0x10139d40), I(int32_t, 0x1b09));
        BF_BlastText(IP(void *, 0x1812), dib, I(uint32_t, 0xd9a6), map, -1, y + 0x1c, line, 0);
        if (I(int32_t, 0x148)) {
            str_printf(line, (const char *)ORIG_PTR(0x10139d50));
            BF_BlastText(IP(void *, 0x1812), dib, I(uint32_t, 0xd9a6), map, -1, y + 0x38, line, 0);
        }
        G(uint32_t, 0x101572c4) = 0;
        G(uint32_t, 0x101572c8) = 0;
        G(uint32_t, 0x101572cc) = 0;
        SpriteSendMessage(HSL, IP(void *, 0x1afd), 4, (const uint32_t *)ORIG_PTR(0x101572c0));
        SpriteSendMessage(HSL, IP(void *, 0x1b01), 4, (const uint32_t *)ORIG_PTR(0x101572c0));
    }
}

/* 0x10047656: with `full`, the player info window is drawn again (and stays up for 5000 /
 * speed ticks, +0xbec1; the statistics are brought up to date first, 0x1007f46e): for each
 * player with a name, from the bottom up, its name, its score (+0x2fb9) and in a network
 * game "/" and its kills (+0x2fc0), in its colour (outside a network game: the local
 * player's, an enemy's, or none for an ally; a player out in grey), and its side's icon.
 * The sprite is redrawn either way. */
void __cdecl net_info_draw(int32_t full)
{
    if (full) {
        I(uint32_t, 0xbec1) = I(uint32_t, 0x17dd) + 5000u / I(uint32_t, 0xd863);
        stats_update(1);
        uint8_t *dib = PTR32_AT(uint8_t *, RtGetResource(IP(void *, ISO_APP), I(uint32_t, 0xbe75) + 1), 0);
        if (!dib)
            return;
        memset(PP(void *, dib, 0x20), 0, (size_t)(P(int32_t, dib, 8) * P(int32_t, dib, 0xc)));
        void *map = ORIG_PTR(0x10142cd8);
        uint8_t row = 0;
        int32_t base = P(int32_t, dib, 0xc) - 0x21, icon_y = P(int32_t, dib, 0xc) - 0x1c;
        char line[80];
        for (uint8_t p = 0; (int32_t)p < I(int32_t, 0x1b1f); p++) {
            const char *name = (const char *)(g_iso + p * ISO_PLAYER_SIZE + 0x1b6d);
            if (!name[0])
                continue;
            if (!I(int32_t, 0x175)) {
                if (p == I(uint32_t, 0x1b65))
                    map = ORIG_PTR(0x101428d8);
                else if (!((1u << (p & 0x1f)) & I(uint8_t, I(int32_t, 0x1b65) * ISO_PLAYER_SIZE + 0x1ba0)))
                    map = ORIG_PTR(0x101418d8);
                else
                    map = NULL;
            } else {
                map = GP(void *, 0x101450d8 + I(int32_t, p * ISO_PLAYER_SIZE + 0x1ba2) * 4);
            }
            if (I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7) >> 8 & 1)
                map = ORIG_PTR(0x10141cd8);
            int32_t y = base + (int32_t)((uint32_t)row * (uint32_t)-0x13);
            str_printf(line, (const char *)ORIG_PTR(0x10139d98), name);
            BF_BlastText(IP(void *, 0x1812), dib, I(uint32_t, 0xd9a6), map, 0x18, y, line, 0);
            str_printf(line, (const char *)ORIG_PTR(0x10139d9c), I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fb9));
            if (!I(int32_t, 0x175)) {
                BF_BlastText(IP(void *, 0x1812), dib, I(uint32_t, 0xd9a6), map, 0xe2, y, line, 0);
            } else {
                BF_BlastText(IP(void *, 0x1812), dib, I(uint32_t, 0xd9a6), map, 0xb1, y, line, 0);
                str_printf(line, (const char *)ORIG_PTR(0x10139da4));
                BF_BlastText(IP(void *, 0x1812), dib, I(uint32_t, 0xd9a6), map, 0xec, y, line, 0);
                str_printf(line, (const char *)ORIG_PTR(0x10139da8), I(int32_t, p * ISO_PLAYER_SIZE + 0x2fc0));
                BF_BlastText(IP(void *, 0x1812), dib, I(uint32_t, 0xd9a6), map, 0xf6, y, line, 0);
            }
            uint32_t res = I(uint8_t, p * ISO_PLAYER_SIZE + 0x1b9f) + I(uint32_t, 0xbe7d) + 1;
            uint8_t *icon = PTR32_AT(uint8_t *, RtGetResource(IP(void *, ISO_APP), res), 0);
            if (!icon)
                return;
            SpriteDibMerge((RtDib *)dib, (RtDib *)icon, P(int32_t, icon, 4), P(int32_t, icon, 0xc), 0, icon_y, 0, 0);
            icon_y -= 0x13;
            row++;
        }
    }
    G(uint32_t, 0x101572c4) = 0;
    G(uint32_t, 0x101572c8) = 0;
    G(uint32_t, 0x101572cc) = 0;
    SpriteSendMessage(HSL, IP(void *, 0xbe79), 4, (const uint32_t *)ORIG_PTR(0x101572c0));
}

/* 0x10047322 (exported): the network player info window opens or closes. Opening loads
 * its sprite (+0xbe75 into +0xbe79, level 0x6144, centred on the view +0xd70e/+0xd722
 * below +0xd72e) and eight copies of the player line sprite (+0xbe7d into +0xbe81/+0xbea1),
 * then draws it (0x10047656); it stays closed when a sprite is missing. Closing deletes
 * the copies, hides the window and unloads both. */
void __stdcall IsoActivateNetPlayerInfoWindowC(uint8_t *iso)
{
    g_iso_SET(iso);
    if (I(int32_t, 0xbe71)) {
        I(int32_t, 0xbe71) = 0;
        I(int32_t, 0xbec1) = 0;
        for (int i = 0; i < 8; i++) {
            RtDelete(IP(void *, ISO_APP), I(uint32_t, 0xbe81 + i * 4));
            IP_SET(void *, 0xbea1 + i * 4, 0);
        }
        SpriteHide(HSL, IP(void *, 0xbe79), 1);
        IP_SET(void *, 0xbe79, 0);
        RtUnload(IP(void *, ISO_APP), I(uint32_t, 0xbe75));
        RtUnload(IP(void *, ISO_APP), I(uint32_t, 0xbe7d));
        return;
    }
    RtLoad(IP(void *, ISO_APP), I(uint32_t, 0xbe75));
    IP_SET(void *, 0xbe79, PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), I(uint32_t, 0xbe75)), 1));
    if (!IP(void *, 0xbe79)) {
        I(int32_t, 0xbe71) = 0;
        return;
    }
    SpriteSetLevel(HSL, IP(void *, 0xbe79), 0x6144);
    uint8_t *dib = PTR32_AT(uint8_t *, RtGetResource(IP(void *, ISO_APP), I(uint32_t, 0xbe75) + 1), 0);
    if (!dib)
        return;
    SpriteSetPosition(HSL, IP(void *, 0xbe79), (I(int32_t, 0xd70e) >> 1) - (int32_t)(P(uint32_t, dib, 8) >> 1),
                      (I(int32_t, 0xd722) >> 1) + I(int32_t, 0xd72e) - (int32_t)(P(uint32_t, dib, 0xc) >> 1) - 1 -
                          iso_free_shift(),
                      0);
    for (int i = 0; i < 8; i++) {
        uint32_t c = RtCopy(IP(void *, ISO_APP), I(uint32_t, 0xbe7d));
        RtLoad(IP(void *, ISO_APP), c);
        I(uint32_t, 0xbe81 + i * 4) = c;
        IP_SET(void *, 0xbea1 + i * 4, PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), c), 1));
        if (!IP(void *, 0xbea1 + i * 4)) {
            I(int32_t, 0xbe71) = 0;
            return;
        }
    }
    I(int32_t, 0xbe71) = 1;
    net_info_draw(1);
}

/* 0x1008dcf2 (exported): unless the game waits for a player (+0x180), the elapsed clock
 * starts again from now (+0xd7fb). (The game state argument is not read; g_iso is used.) */
void __stdcall IsoResetElapsedClockC(uint8_t *iso)
{
    (void)iso;
    if (!I(uint8_t, 0x180))
        I(uint32_t, 0xd7fb) = iso_time_ms();
}

/* 0x10047b75 (exported): the game window loses (`away` 1) or regains (0) the focus.
 * Outside a network game (and +0xd90c clear) the game pauses when it loses the focus,
 * unless it was paused already (kept in +0xd948), and unpauses on return only if it was
 * not paused before; the elapsed clock restarts on return. In a network game with
 * +0xd946 the local player tells the others it is away or back (0xc62; flag bit 2, its
 * timeout 0x2d); on return the first other player in the match who waits holds the pause
 * (+0x180 set), or else the clock restarts. (The original calls IsoPauseGame with one
 * argument too few; harmless there, and the argument is not read.) */
void __stdcall IsoTaskSwitchC(uint8_t *iso, uint32_t away)
{
    g_iso_SET(iso);
    if (!I(int32_t, 0x175)) {
        if (I(uint8_t, 0xd90c))
            return;
        int go = 0;
        if (away) {
            I(uint8_t, 0xd948) = I(uint8_t, 0x17e);
            go = !I(uint8_t, 0x17e);
        } else {
            go = !I(uint8_t, 0xd948);
        }
        if (go)
            IsoPauseGame(g_iso, away, 0);
        if (!away)
            IsoResetElapsedClockC(g_iso);
        return;
    }
    if (!I(uint8_t, 0xd946))
        return;
    uint32_t m[2] = {I(uint32_t, 0x17dd), away};
    int32_t me = I(int32_t, 0x1b65);
    I(uint16_t, me * ISO_PLAYER_SIZE + 0x2fc7) = (uint16_t)((I(uint16_t, me * ISO_PLAYER_SIZE + 0x2fc7) & 0xfffb) | (away & 1) << 2);
    I(int16_t, me * ISO_PLAYER_SIZE + 0x2fc5) = 0x2d;
    dp_send(I(uint32_t, 0x1816), 0, 1, 0xc62, m, 8);
    if (away)
        return;
    if (I(int32_t, 0xd813))
        plat_mutex_lock(CS(0x1017bc28));
    for (int32_t q = 0; q < I(int32_t, 0x1b1f); q++) {
        uint16_t f = I(uint16_t, q * ISO_PLAYER_SIZE + 0x2fc7);
        if (me != q && (f >> 9 & 1) && ((f & 1) || (f >> 2 & 1)) && !(f >> 3 & 1)) {
            I(uint8_t, 0xd916) = (uint8_t)q;
            I(int32_t, 0x1b09) = I(int16_t, q * ISO_PLAYER_SIZE + 0x2fc5);
            I(int32_t, 0x1b05) = q;
            I(uint8_t, 0x180) = 1;
            if (I(int32_t, 0xd813))
                plat_mutex_unlock(CS(0x1017bc28));
            return;
        }
    }
    IsoResetElapsedClockC(g_iso);
    if (I(int32_t, 0xd813))
        plat_mutex_unlock(CS(0x1017bc28));
}
