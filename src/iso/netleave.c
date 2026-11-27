/* The game logic, 0x10041406-0x10041cca: in a network game, a player leaving (its id plus
 * 1), on every machine. When the host leaves, the first player still in becomes host. */
#include "iso_core.h"
#include "netleave.h"

#define dp_num_players ORIG(uint32_t(__cdecl *)(uint32_t), 0x1011206e)
#define dp_destroy_player_remote ORIG(uint32_t(__cdecl *)(uint32_t, int32_t), 0x10112056)
#define dp_destroy_player_remote_client ORIG(uint32_t(__cdecl *)(uint32_t, int32_t), 0x1011207a)
#define net_ordinal_27 ORIG(uint32_t(__cdecl *)(uint32_t, int, int), 0x1011204a)
#define run_msg ORIG(int(__cdecl *)(uint32_t, void *), 0x100f48ec) /* RtRunMsg */
#define unit_kill ORIG(void(__cdecl *)(uint32_t, int, int, int), 0x1000f5e5)
#define fn_100562e2 ORIG(void(__cdecl *)(int, uint32_t), 0x100562e2)
#define net_send_defeat ORIG(void(__cdecl *)(uint32_t, int, int), 0x100350a3)
#define player_left ORIG(uint32_t(__cdecl *)(int32_t), 0x10041406)
#define NF(p) I(uint16_t, (p) * ISO_PLAYER_SIZE + 0x2fc7)
#define TIMEOUT(p) I(int16_t, (p) * ISO_PLAYER_SIZE + 0x2fc5)
#define READY I(int32_t, 0x1b17)
#define LOCAL I(int32_t, 0x1b65)
#define PLAYERS I(int32_t, 0x1b1f)

static void end_game(void)
{
#pragma pack(push, 1)
    struct {
        uint16_t zero0;
        uint32_t id;    /* iso+0x1aba */
        uint8_t zero6[3];
        uint8_t kind;   /* 3 */
        uint32_t a, b, c;
        uint8_t zero16[0xc];
    } m = {0};
#pragma pack(pop)
    _Static_assert(sizeof m == 0x22, "post size");
    m.id = I(uint32_t, 0x1aba);
    m.kind = 3;
    m.a = 2;
    m.b = 0;
    m.c = 1;
    run_msg(I(uint32_t, 0x180e), &m);
}

/* 0x10041406: player `player` (its id plus 1) left. The first time (flag 8 not yet set)
 * it is counted out and marked gone (flags: 1 and 4 off, 0x100 and 8 on; its timeout and
 * last round trip cleared); when the local player is the one leaving, only it remains.
 * With fewer than two left, the other players' units die (0x20) and the game ends (or,
 * with iso+0xd90f, goes to 0x100562e2); otherwise, when the leaver held the pause
 * (iso+0xd916 with +0x180), the next player still in takes it.
 * Then: a leaver who was the host (+0x15c) is replaced by the first player still in
 * (flags 0x200 on, 8 and 0x100 off), who takes over as host if it is this machine. The host
 * announces the leaver's defeat; a leaver with the chat window open (+0x179) closes it.
 * Returns 0 before the game started (+0x154).
 * original: with no player still in, the new host's index is left uninitialised; ours uses
 * -1 (so +0x15c becomes 0) */
uint32_t __cdecl net_player_left(int32_t player)
{
    int32_t p = player - 1;
    if (!I(int32_t, 0x154))
        return 0;
    if (!(NF(p) >> 3 & 1)) {
        READY--;
        NF(p) &= 0xfffe;
        TIMEOUT(p) = 0;
        NF(p) |= 0x100;
        NF(p) &= 0xfffb;
        NF(p) |= 8;
        I(uint32_t, p * ISO_PLAYER_SIZE + 0x2fc0) = 0;
        if (LOCAL == p)
            READY = 1;
        if (READY < 2) {
            if (I(uint8_t, 0x180))
                I(uint8_t, 0x180) = 0;
            for (int32_t i = 0; i < I(int32_t, 0x1b43); i++) {
                uint16_t id = (uint16_t)I(uint32_t *, 0xd67a)[i];
                uint8_t *u = id ? iso_unit(id) : 0;
                if (u && P(uint8_t, u, U_PLAYER) != (uint32_t)LOCAL)
                    unit_kill(id, 0x20, 0, 0);
            }
            if (!I(uint8_t, 0xd90f))
                end_game();
            else
                fn_100562e2(LOCAL != p, 0);
        } else if (I(uint8_t, 0x180) && I(uint8_t, 0xd916) == (uint32_t)p) {
            for (int32_t i = 0; i < PLAYERS; i++) {
                uint16_t f = NF(i);
                if (I(uint8_t, 0xd916) != (uint32_t)i && (f >> 9 & 1) && ((f & 1) || (f >> 2 & 1)) && !(f >> 3 & 1)) {
                    I(uint8_t, 0xd916) = (uint8_t)i;
                    int32_t t = TIMEOUT(i);
                    I(int32_t, 0x1b09) = t > 0 ? 1 : t;
                    I(int32_t, 0x1b05) = i;
                    break;
                }
            }
            if (I(uint8_t, 0xd916) == (uint32_t)p)
                I(uint8_t, 0x180) = 0;
        }
    }
    if (I(uint8_t, 0xd8cb) + 1 == player)
        I(int32_t, 0xd8c3) = 0;
    if (I(int32_t, 0x15c) == player && READY > 1) {
        int32_t next = -1;
        for (int32_t i = 0; i < PLAYERS; i++) {
            uint16_t f = NF(i);
            if ((f >> 9 & 1) && !(f >> 3 & 1) && !(f >> 8 & 1)) {
                next = i;
                break;
            }
        }
        if (!I(int32_t, 0x148) && LOCAL == next) {
            int32_t n = (int32_t)dp_num_players(I(uint32_t, 0x1816));
            I(int32_t, 0x148) = 1;
            I(uint8_t, 0xd947) = 1;
            I(uint32_t, 0xd873) = timeGetTime();
            I(int32_t, 0xd88b) = READY;
            I(int32_t, 0xd887) = 0;
            for (int32_t i = 0; i < n; i++)
                NF(i) |= 2;
        }
        I(int32_t, 0x15c) = next + 1;
    }
    if (I(int32_t, 0x148) && READY > 1)
        net_send_defeat((uint32_t)p, 1, 0);
    if (I(int32_t, 0x179) == player && I(uint8_t, 0x17e)) {
        I(uint8_t, 0x17e) = 0;
        net_ordinal_27(I(uint32_t, 0x181a), 0, 0);
    }
    return 1;
}

/* 0x10041c26: player `player` is dropped: it leaves here, and the host (or, on the others,
 * a leaver that was host) is removed from the session */
uint32_t __cdecl net_player_dropped(int32_t player)
{
    player_left(player);
    if (I(int32_t, 0x148))
        dp_destroy_player_remote(I(uint32_t, 0x1816), player);
    else if (I(int32_t, 0x15c) == player)
        dp_destroy_player_remote_client(I(uint32_t, 0x1816), player);
    return 1;
}
