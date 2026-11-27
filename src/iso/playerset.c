/* The game logic, 0x100562e2-0x10057b3b: a match won or lost, a player's name, and
 * alliances between players. */
#include "iso_core.h"
#include "playerset.h"
#include "screen.h"
#include "debugtime.h"

#define debug_print ORIG(int32_t(__cdecl *)(int32_t, const char *, ...), 0x10095e98)
#define mark_enemies ORIG(void(__cdecl *)(uint32_t), 0x1007f73e)
#define player_lost ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x10053a65)
#define IsoNetWindow ORIG(void(__stdcall *)(uint8_t *, int, int, int), 0x10046d25)
#define run_msg ORIG(int(__cdecl *)(uint32_t, void *), 0x100f48ec) /* RtRunMsg */
#define g_strcpy ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c70)
#define uncover_allied_fog ORIG(void(__cdecl *)(uint32_t), 0x10091400)
#define refresh_allies ORIG(void(__cdecl *)(void), 0x1007117a)

#define PLAYER(p, type, off) I(type, (p) * ISO_PLAYER_SIZE + (off))
#define ALLIES(p) PLAYER(p, uint8_t, 0x1ba0)
#define IN_MATCH(p) (PLAYER(p, uint16_t, 0x2fc7) >> 9 & 1)

/* 0x100562e2: this player won (`won`) or lost. Outside a network game 0x1007f73e runs with
 * the result (1 won, 0 lost) as its player. In a network game of more than one player, a
 * loss with `out` shows the map (iso+0x12c) and takes this player out (0x10053a65). Then,
 * when the game has its window (iso+0x1aba), the network window closes if open and a
 * message of kind 3 (won, out) goes to it; its result is returned, else 0 */
int __cdecl game_over(uint32_t won, uint8_t out)
{
    debug_print(6, (const char *)ORIG_PTR(0x1013e714), won, out);
    debug_print(0x10, (const char *)ORIG_PTR(0x1013e738), (const char *)ORIG_PTR(won ? 0x1013e72c : 0x1013e730),
                out); /* "WON", "LOST" */
    if (!I(int32_t, 0x175))
        mark_enemies(won ? 1 : 0);
    if (I(int32_t, 0x175) && I(int32_t, 0x1b1b) > 1 && !won && out) {
        debug_print(6, (const char *)ORIG_PTR(0x1013e76c));
        I(int32_t, 0x12c) = 1;
        radar_show(I(int32_t, 0x12c));
        player_lost((uint32_t)I(int32_t, 0x1b65), 0);
    }
    if (!I(uint32_t, 0x1aba))
        return 0;
    if (I(int32_t, 0x1af1))
        IsoNetWindow(g_iso, 1, -1, -1);
    debug_print(6, (const char *)ORIG_PTR(0x1013e780));
    I(int32_t, 0x168) = 1;
#pragma pack(push, 1)
    struct {
        uint16_t zero0;
        uint32_t id; /* iso+0x1aba */
        uint8_t zero6[3];
        uint8_t kind; /* 3 */
        uint32_t won, out, zero;
        uint8_t zero16[0xc];
    } m = {0};
#pragma pack(pop)
    _Static_assert(sizeof m == 0x22, "post size");
    m.id = I(uint32_t, 0x1aba);
    m.kind = 3;
    m.won = won;
    m.out = out;
    m.zero = 0;
    return run_msg(I(uint32_t, ISO_APP), &m);
}

/* 0x100566f5: player `player`'s name from string `id`. A name that is not empty puts the
 * player in the match (network flag 0x200) and raises the number of players to include it.
 * 0 when there is no such string */
int __cdecl IsoSetPlayerName(void *iso, int32_t player, uint32_t id)
{
    g_iso = iso;
    const char *s = RtGetString(I(void *, ISO_APP), id);
    if (!s)
        return 0;
    char *name = (char *)g_iso + player * ISO_PLAYER_SIZE + 0x1b6d;
    g_strcpy(name, s);
    DebugStr((const char *)ORIG_PTR(0x1013e7a0), player, name); /* "Setting player %d's name to %s" */
    if (*s) {
        PLAYER(player, uint16_t, 0x2fc7) |= 0x200;
        if (I(int32_t, 0x1b1f) < player + 1)
            I(int32_t, 0x1b1f) = player + 1;
        debug_print(9, (const char *)ORIG_PTR(0x1013e7c0), s, I(int32_t, 0x1b1f));
    }
    return 1;
}

/* 0x10057b3b: players `a` and `b` become allies or stop being allies, both ways, when
 * alliances are on (iso+0x118) and both are in the match. With `share`, a new ally's
 * fog is uncovered for this player (the test before it, that b now counts a as an ally, is
 * always true). Returns 1, or 0 when nothing was done */
int __cdecl IsoSetAlliance(void *iso, uint32_t a, uint32_t b, int32_t allied, int32_t share)
{
    g_iso = iso;
    if (!I(int32_t, 0x118))
        return 0;
    if (!IN_MATCH(a) || !IN_MATCH(b))
        return 0;
    if (allied) {
        ALLIES(a) |= (uint8_t)(1u << (b & 0x1f));
        ALLIES(b) |= (uint8_t)(1u << (a & 0x1f));
        if ((ALLIES(b) & (1u << (a & 0x1f))) && share) {
            if ((uint32_t)I(int32_t, 0x1b65) == a)
                uncover_allied_fog(b);
            if ((uint32_t)I(int32_t, 0x1b65) == b)
                uncover_allied_fog(a);
        }
    } else {
        ALLIES(a) &= (uint8_t)~(1u << (b & 0x1f));
        ALLIES(b) &= (uint8_t)~(1u << (a & 0x1f));
    }
    if (allied)
        wsprintfA((char *)g_iso + 0xdea, (const char *)ORIG_PTR(0x1013ea6c), a, b);
    iso_debug_log(); /* the original passes (6, iso+0xdea) */
    refresh_allies();
    return 1;
}
