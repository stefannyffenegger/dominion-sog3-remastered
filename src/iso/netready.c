/* The game logic, 0x1003eb70-0x1003f29c: in a network game, the players other than the host
 * tell it they are ready, and send checksums of five game tables; the host compares them
 * with its own (iso+0xd8f0..0xd900). A player whose tables differ is dropped: when it joins
 * ("Player %s tables wrong") or in the game ("Booting player %s - CHEATING DETECTED"). */
#include "iso_core.h"
#include "netready.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define dp_num_players ORIG(uint32_t(__cdecl *)(uint32_t), 0x1011206e)
#define dp_is_mplayer ORIG(int(__cdecl *)(void), 0x10112074)
#define dp_destroy_player_remote ORIG(uint32_t(__cdecl *)(uint32_t, int32_t), 0x10112056)
#define table_sum ORIG(uint32_t(__cdecl *)(const void *, uint32_t), 0x10112044) /* import ordinal 48 */
#define host_set_start_locations ORIG(void(__cdecl *)(uint8_t *), 0x1005428f) /* IsoHostSetStartLocations */
#define net_player_dropped ORIG(void(__cdecl *)(uint32_t), 0x10041c26)
#define player_message ORIG(void(__cdecl *)(uint32_t, const char *, int), 0x1003ba11)
#define message_box ORIG(void(__cdecl *)(int, const char *, const char *, int), 0x1005c515)
#define orig_sprintf ORIG(int(__cdecl *)(char *, const char *, ...), 0x100f6f40)
#define run_msg ORIG(int(__cdecl *)(uint32_t, void *), 0x100f48ec) /* RtRunMsg */
#define PLAYER_NAME(p) ((const char *)(g_iso + ((p) - 1) * ISO_PLAYER_SIZE + 0x1b6d))
#define READY I(int32_t, 0x1b17)
#define MSG_TABLE_SUMS 0xc68

/* the message's five checksums (from +4) against the host's */
static int sums_match(const uint8_t *m)
{
    for (int i = 0; i < 5; i++)
        if (I(int32_t, 0xd8f0 + i * 4) != P(int32_t, m, 4 + i * 4))
            return 0;
    return 1;
}

/* with fewer than two other players left the game ends (iso+0x168) */
static int end_game(void)
{
#pragma pack(push, 1)
    struct {
        uint16_t zero0;
        uint32_t id;    /* iso+0x1aba */
        uint8_t zero6[3];
        uint8_t kind;   /* 3 */
        uint32_t a, b, c;
        uint8_t zero16[0xc];
    } p = {0};
#pragma pack(pop)
    _Static_assert(sizeof p == 0x22, "post size");
    I(int32_t, 0x168) = 1;
    p.id = I(uint32_t, 0x1aba);
    p.kind = 3;
    p.a = 2;
    p.b = 0;
    p.c = 1;
    return run_msg(I(uint32_t, 0x180e), &p);
}

static void start_when_all_ready(void)
{
    I(int32_t, 0xd94e) = 1;
    host_set_start_locations(g_iso);
}

/* 0x1003eb70: player `from` (its id plus 1) is ready, with its table checksums. The host
 * counts it (+0x1b17, counted on the others too) and marks it (flag 0x40); once all are
 * ready it sets the start locations. Outside a multiplayer lobby game (DPIsMPlayer) a player
 * with other tables is dropped with a message box, which may end the game. The first
 * argument is unused */
uint32_t __cdecl net_receive_player_ready(uint32_t unused, int32_t from, const uint8_t *m)
{
    (void)unused;
    READY++;
    if (!I(int32_t, 0x148))
        return 1;
    if (!dp_is_mplayer() && !sums_match(m)) {
        char text[80];
        int32_t others = (int32_t)dp_num_players(I(uint32_t, 0x1816)) - 1;
        orig_sprintf(text, (const char *)ORIG_PTR(0x1013901c), PLAYER_NAME(from));
        message_box(0, text, (const char *)ORIG_PTR(0x10139034), 0);
        dp_destroy_player_remote(I(uint32_t, 0x1816), from);
        if (others < 2)
            return (uint32_t)end_game();
        if (READY == others) {
            I(uint16_t, I(int32_t, 0x1b65) * ISO_PLAYER_SIZE + 0x2fc5) = 0x2d;
            start_when_all_ready();
        }
        return 0;
    }
    I(uint16_t, (from - 1) * ISO_PLAYER_SIZE + 0x2fc7) |= 0x40;
    if ((int32_t)dp_num_players(I(uint32_t, 0x1816)) == READY)
        start_when_all_ready();
    return 1;
}

/* 0x1003eed5: a player other than the host sends the checksums of five tables (0xc68:
 * the tick, then the sums of iso+0x197c, 0x1990, 0x18ec, 0x1968 and 0x18e4, each a block
 * of +0x28 by +0x2c). Returns whether it sent */
int __cdecl net_send_table_sums(void)
{
    static const uint16_t tables[5] = {0x197c, 0x1990, 0x18ec, 0x1968, 0x18e4};
    uint32_t m[6];
    if (I(int32_t, 0x148))
        return 0;
    for (int i = 0; i < 5; i++) {
        const uint8_t *t = I(uint8_t *, tables[i]);
        m[1 + i] = table_sum(*(void *const *)t, P(uint32_t, t, 0x2c) * P(uint32_t, t, 0x28));
    }
    m[0] = I(uint32_t, 0x17dd);
    dp_send(I(uint32_t, 0x1816), 0, 1, MSG_TABLE_SUMS, m, sizeof m);
    return 1;
}

/* 0x1003f07d: on the host, a player's checksums (0xc68). A player with other tables is
 * booted: everyone is told, it is dropped (0x10041c26), and with fewer than two other
 * players left the game ends. The first argument is unused */
uint32_t __cdecl net_receive_table_sums(uint32_t unused, int32_t from, const uint8_t *m)
{
    (void)unused;
    if (!I(int32_t, 0x148) || sums_match(m))
        return 1;
    char text[80];
    orig_sprintf(text, (const char *)ORIG_PTR(0x10139124), PLAYER_NAME(from));
    for (uint8_t p = 0; p < 8; p++)
        player_message(p, text, 0);
    net_player_dropped((uint32_t)from);
    int32_t others = (int32_t)dp_num_players(I(uint32_t, 0x1816)) - 1;
    if (others < 2)
        return (uint32_t)end_game();
    return 0;
}
