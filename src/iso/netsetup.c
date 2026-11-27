/* The game logic: small exports for setting up a network game: the network delay, the
 * chat windows, the host's options, this player ready to start, and the network timer. */
#include "iso_core.h"
#include "netsetup.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define dp_num_players ORIG(uint32_t(__cdecl *)(uint32_t), 0x1011206e)
#define host_set_start_locations ORIG(void(__cdecl *)(uint8_t *), 0x1005428f) /* IsoHostSetStartLocations */
#define table_get ORIG(int32_t(__cdecl *)(uint32_t *, int, int), 0x10006459)
#define dp_max_buf_len ORIG(uint32_t(__cdecl *)(uint32_t), 0x10112068)
#define dp_host_player ORIG(uint32_t(__cdecl *)(uint32_t), 0x10112092)
#define dp_game_data ORIG(int(__cdecl *)(uint32_t, void *, void *, void *, void *), 0x1011208c)
#define dp_player_event ORIG(HANDLE(__cdecl *)(uint32_t), 0x10112086)
#define begin_thread ORIG(uintptr_t(__cdecl *)(void *, unsigned, void *, void *, unsigned, unsigned *), 0x100f7030)
#define send_first_turn ORIG(uint32_t(__cdecl *)(void), 0x10033be1)
#define INI_INT(sec, key, def, file) \
    GetPrivateProfileIntA((const char *)ORIG_PTR(sec), (const char *)ORIG_PTR(key), def, (const char *)ORIG_PTR(file))
#define READY I(int32_t, 0x1b17)
#define MSG_PLAYER_READY 0xc48

/* 0x1004527f */
void __stdcall IsoSetNetDelay(uint8_t *iso, uint32_t delay)
{
    g_iso = iso;
    I(uint32_t, 0xd867) = delay;
}

/* 0x100452d7: starts the network side of a match: the host, the session's game data (its
 * low word to iso+0xd922 and +0xd89b, its high word / 5 to +0xd8ec), the clocks, from
 * dominion.ini ResourceUpdate (iso+0xd932, default 1666) and PauseNetForTaskSwitch, every
 * player's network flags reset (timeout 45, this player 60 unless it hosts), the 128 KB
 * message queue, the events, the locks, and the network thread (its handle in iso+0xd813).
 * A player other than the host then sends its first turn. Returns 1 */
uint32_t __stdcall IsoInitNetProcess(uint8_t *iso, uint32_t arg)
{
    g_iso = iso;
    dp_max_buf_len(I(uint32_t, 0x1816)); /* not kept */
    I(int32_t, 0x160) = 0;
    READY = 0;
    I(int32_t, 0x164) = 0;
    I(int32_t, 0x1b1b) = 0;
    I(int32_t, 0xd857) = 0;
    I(uint32_t, 0x15c) = dp_host_player(I(uint32_t, 0x1816));
    uint32_t a, data, c, d;
    dp_game_data(I(uint32_t, 0x1816), &a, &data, &c, &d);
    I(uint32_t, 0xd922) = data & 0xffff;
    I(uint32_t, 0xd89b) = I(uint32_t, 0xd922);
    if (!I(int32_t, 0x148)) {
        I(uint8_t, 0xd910) = 0;
        I(uint32_t, 0xd873) = timeGetTime();
    } else {
        I(uint32_t, 0xd873) = timeGetTime();
        I(uint8_t, 0xd910) = 1;
    }
    I(uint32_t, 0xd7fb) = timeGetTime();
    I(int32_t, 0xd911) = 1;
    I(uint32_t, 0xd8ec) = (data >> 16) / 5;
    I(uint32_t, 0xd91e) = timeGetTime();
    I(uint32_t, 0xd932) = INI_INT(0x10139bf8, 0x10139be8, 0x682, 0x10139bd8);
    I(uint32_t, 0xd92e) = I(uint32_t, 0xd932);
    I(uint32_t, 0xd887) = 0;
    I(uint32_t, 0xd88b) = (uint32_t)READY;
    I(uint32_t, 0xd88f) = 0;
    I(uint32_t, 0xd867) = 10;
    I(uint32_t, 0xd86f) = timeGetTime();
    I(int32_t, 0xd803) = 0;
    I(uint8_t, 0xd946) = (uint8_t)INI_INT(0x10139c2c, 0x10139c14, 0, 0x10139c04);
    I(int32_t, 0x1b1f) = 0;
    for (int p = 0; p < 8; p++) {
        uint8_t *r = g_iso + p * ISO_PLAYER_SIZE;
        P(uint8_t, r, 0x2fc4) = 0;
        P(uint16_t, r, 0x2fc5) = 0x2d;
        P(uint16_t, r, 0x2fc7) = (uint16_t)((P(uint16_t, r, 0x2fc7) & ~0x1ffu) | 2);
        P(uint8_t, r, 0x2fc9) = 0;
    }
    I(uint16_t, I(int32_t, 0x1b65) * ISO_PLAYER_SIZE + 0x2fc5) = I(int32_t, 0x148) ? 0x2d : 0x3c;
    I(int32_t, 0xd918) = 0;
    I(uint8_t, 0xd949) = 0;
    I(int32_t, 0xd94e) = 0;
    if (!I(void *, 0x1ac7))
        I(void *, 0x1ac7) = winmalloc(0x20000, 1);
    I(uint32_t, 0x1aed) = 0;
    I(uint32_t, 0x1ae9) = 0;
    I(HANDLE, 0xd807) = dp_player_event(I(uint32_t, 0x1816));
    I(HANDLE, 0xd80b) = CreateEventA(NULL, TRUE, FALSE, NULL);
    I(HANDLE, 0xd80f) = CreateEventA(NULL, TRUE, FALSE, NULL);
    I(uint32_t, 0x1add) = arg;
    I(uint32_t, 0xd8bf) = 0;
    I(uint32_t, 0xd86b) = 0;
    static const uint32_t locks[] = {0x1017bb68, 0x1017bcd8, 0x1017bc28, 0x1017bcc0, 0x1017c788};
    for (int i = 0; i < 5; i++)
        InitializeCriticalSection((LPCRITICAL_SECTION)ORIG_PTR(locks[i]));
    unsigned thread_id;
    I(uintptr_t, 0xd813) = begin_thread(NULL, 0, ORIG_PTR(0x10045ab0), iso, 0, &thread_id); /* IsoNetworkLoop */
    if (!I(int32_t, 0x148))
        send_first_turn();
    return 1;
}

/* 0x1004616f: the five chat windows: from resource table `windows`, each window's two
 * resources (the first one's sprite at level 0x6018), their text (iso+0xa22) cleared; resource
 * `font` (its first dword) and `value` are kept too */
void __stdcall IsoInitChat(uint8_t *iso, uint32_t windows, uint32_t value, uint32_t font)
{
    g_iso = iso;
    if (!RtLoad(I(void *, ISO_APP), windows))
        return;
    uint32_t *t = *(uint32_t **)RtGetResource(I(void *, ISO_APP), windows);
    if (!RtLoad(I(void *, ISO_APP), font))
        return;
    memset(g_iso + 0xa22, 0, 0x3c0);
    for (uint32_t i = 0; i < 5; i++) {
        uint8_t *w = g_iso + 0xd952 + i * 0x10;
        P(uint32_t, w, 4) = 0;
        P(int32_t, w, 8) = table_get(t, (int)i, 0);
        P(int32_t, w, 0xc) = table_get(t, (int)i, 1);
        P(void *, w, 0) = *(void **)((uint8_t *)RtGetResource(I(void *, ISO_APP), P(uint32_t, w, 8)) + 4);
        SpriteSetLevel(I(void *, ISO_HSL), P(void *, w, 0), 0x6018);
        I(uint16_t, 0xae0 + i * 0xc0) = 0xffff;
    }
    I(uint32_t, 0xd9a2) = *(uint32_t *)RtGetResource(I(void *, ISO_APP), font);
    I(uint32_t, 0xd9a6) = value;
}

/* 0x100463f5 */
void __stdcall IsoSetHostOptions(uint8_t *iso, uint32_t a, uint32_t b, uint32_t c)
{
    g_iso = iso;
    I(uint32_t, 0xd9ca) = a;
    I(uint32_t, 0xd9ce) = b;
    I(uint32_t, 0xd9d6) = c;
}

/* 0x1004643c: this player is ready. A player other than the host counts itself and tells
 * the host, with the five table checksums; then it counts itself again (so twice; kept).
 * The host starts the game when all players are ready */
void __stdcall IsoSendReadyToStart(uint8_t *iso)
{
    g_iso = iso;
    struct {
        uint32_t time, sums[5];
    } m;
    _Static_assert(sizeof m == 0x18, "message size");
    m.time = I(uint32_t, 0x17dd);
    for (int i = 0; i < 5; i++)
        m.sums[i] = I(uint32_t, 0xd8f0 + i * 4);
    if (!I(int32_t, 0x148)) {
        READY++;
        dp_send(I(uint32_t, 0x1816), 0, 1, MSG_PLAYER_READY, &m, sizeof m);
    }
    READY++;
    I(int32_t, 0x160) = 1;
    if (I(int32_t, 0x148) && (int32_t)dp_num_players(I(uint32_t, 0x1816)) == READY) {
        I(int32_t, 0xd94e) = 1;
        host_set_start_locations(g_iso);
    }
}

/* 0x10047f2d: a new network timer (iso+0xd936) starts with its value, now */
void __stdcall IsoSetNetworkTimer(uint8_t *iso, int32_t timer, uint32_t value)
{
    g_iso = iso;
    if (I(int32_t, 0xd936) == timer)
        return;
    I(int32_t, 0xd936) = timer;
    I(uint32_t, 0xd93a) = value;
    I(uint32_t, 0xd93e) = timeGetTime();
    I(uint32_t, 0xd942) = 0;
}
