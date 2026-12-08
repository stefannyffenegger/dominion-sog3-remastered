/* The game logic, 0x100562e2-0x10057b3b: a match won or lost, a player's name, and
 * alliances between players. */
#include "iso_core.h"
#include "sound.h"
#include "tilepos.h"
#include "savegame.h"
#include "radarmap.h"
#include "vision.h"
#include "playerset.h"
#include "screen.h"
#include "debugtime.h"
#include "netexports.h"
#include "vehcargo.h"
#include "crt.h"
#include "imports.h"
#include "strfmt.h"

#define IsoNetWindow ((void(__stdcall *)(uint8_t *, int, int, int))(void *)&IsoNetWindowC)
#define run_msg ((int(__cdecl *)(uint32_t, void *))imp_RtRunMsg) /* RtRunMsg */
#define g_strcpy crt_strcpy
#define uncover_allied_fog ((void(__cdecl *)(uint32_t))(void *)&ally_fog_uncover)
#define refresh_allies ((void(__cdecl *)(void))(void *)&radar_redraw_wells)

#define PLAYER(p, type, off) I(type, (p) * ISO_PLAYER_SIZE + (off))
#define ALLIES(p) PLAYER(p, uint8_t, 0x1ba0)
#define IN_MATCH(p) (PLAYER(p, uint16_t, 0x2fc7) >> 9 & 1)

/* 0x100562e2: this player won (`won`) or lost. Outside a network game 0x1007f73e runs with
 * the result (1 won, 0 lost) as its player. In a network game of more than one player, a
 * loss with `out` shows the map (iso+0x12c) and lifts this player's fog (`set_fog`). Then,
 * when the game has its window (iso+0x1aba), the network window closes if open and a
 * message of kind 3 (won, out) goes to it; its result is returned, else 0 */
int __cdecl game_over(uint32_t won, uint8_t out)
{
    iso_debug_print(6, (const char *)ORIG_PTR(0x1013e714), won, out);
    iso_debug_print(0x10, (const char *)ORIG_PTR(0x1013e738), (const char *)ORIG_PTR(won ? 0x1013e72c : 0x1013e730),
                out); /* "WON", "LOST" */
    if (!I(int32_t, 0x175))
        player_beaten_mark(won ? 1 : 0);
    if (I(int32_t, 0x175) && I(int32_t, 0x1b1b) > 1 && !won && out) {
        iso_debug_print(6, (const char *)ORIG_PTR(0x1013e76c));
        I(int32_t, 0x12c) = 1;
        radar_show(I(int32_t, 0x12c));
        set_fog((uint32_t)I(int32_t, 0x1b65), 0);
    }
    if (!I(uint32_t, 0x1aba))
        return 0;
    if (I(int32_t, 0x1af1))
        IsoNetWindow(g_iso, 1, -1, -1);
    iso_debug_print(6, (const char *)ORIG_PTR(0x1013e780));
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
    g_iso_SET(iso);
    const char *s = RtGetString(IP(void *, ISO_APP), id);
    if (!s)
        return 0;
    char *name = (char *)g_iso + player * ISO_PLAYER_SIZE + 0x1b6d;
    g_strcpy(name, s);
    DebugStr((const char *)ORIG_PTR(0x1013e7a0), player, name); /* "Setting player %d's name to %s" */
    if (*s) {
        PLAYER(player, uint16_t, 0x2fc7) |= 0x200;
        if (I(int32_t, 0x1b1f) < player + 1)
            I(int32_t, 0x1b1f) = player + 1;
        iso_debug_print(9, (const char *)ORIG_PTR(0x1013e7c0), s, I(int32_t, 0x1b1f));
    }
    return 1;
}

/* 0x10057b3b: players `a` and `b` become allies or stop being allies, both ways, when
 * alliances are on (iso+0x118) and both are in the match. With `share`, a new ally's
 * fog is uncovered for this player (the test before it, that b now counts a as an ally, is
 * always true). Returns 1, or 0 when nothing was done */
int __cdecl IsoSetAlliance(void *iso, uint32_t a, uint32_t b, int32_t allied, int32_t share)
{
    g_iso_SET(iso);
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
        str_printf((char *)g_iso + 0xdea, (const char *)ORIG_PTR(0x1013ea6c), a, b);
    iso_debug_log(); /* the original passes (6, iso+0xdea) */
    refresh_allies();
    return 1;
}

/* 0x10053a65: player `player`'s fog of war. Mode 0 lifts it: every cell seen (+0x1904 top
 * byte bit), and for the local player the fog picture (+0x1960 +0x10) and +0x17a7 cleared.
 * Modes 1 and 2 bring it back: no cell seen, for the local player the fog picture full, and
 * the radar's fog picture (+0xbf02) set to 10; then each of the player's units sees around
 * it again (`iso_reveal`, radius 6, or 8 for kinds 4 and up; state 1 becomes 2). Then the
 * radar's fog is drawn again and the screen refreshed. Other modes only log. */
void __cdecl set_fog(uint32_t player, uint32_t mode)
{
    uint8_t *rf = IP(uint8_t *, 0xbf02);
    uint32_t cells = (uint32_t)(I(int32_t, ISO_MAP_W) * I(int32_t, ISO_MAP_H));
    size_t shade = (size_t)I(uint16_t, 0x17b9) * I(uint16_t, 0x17ab);
    uint32_t bit = 1u << (player & 0x1f);
    if (mode == 0) {
        if (I(uint32_t, 0x1b65) == player) {
            memset(PP(void *, IP(uint8_t *, 0x1960), 0x10), 0, cells);
            memset(IP(void *, 0x17a7), 0, shade);
        }
        for (uint32_t i = 0; i < cells; i++) {
            uint32_t *c = &IP(uint32_t *, 0x1904)[i];
            *c = (*c >> 24 | bit) << 24 | (*c & 0xffffff);
        }
    } else if (mode > 2) {
        DebugStr((const char *)ORIG_PTR(0x1013d9f8));
        return;
    } else {
        if (I(uint32_t, 0x1b65) == player) {
            memset(PP(void *, IP(uint8_t *, 0x1960), 0x10), 1, cells);
            memset(IP(void *, 0x17a7), 0, shade);
            memset(PP(void *, rf, 0x20), 10, (size_t)(P(int32_t, rf, 8) * P(int32_t, rf, 0xc)));
        }
        for (uint32_t i = 0; i < cells; i++) {
            uint32_t *c = &IP(uint32_t *, 0x1904)[i];
            *c = (*c >> 24 & ~bit) << 24 | (*c & 0xffffff);
        }
        for (int32_t k = 0; k < I(int32_t, 0x1b43); k++) {
            uint8_t *u = IPA(uint8_t *, ISO_UNITS, IP(int32_t *, 0xd67a)[k]);
            if (!u || P(uint8_t, u, 0x14) != player)
                continue;
            iso_reveal(P(int16_t, u, 0x52), (uint32_t)(int32_t)P(int16_t, u, 0x54), player,
                       P(int32_t, PP(uint8_t *, u, 0x32), 0x74) < 4 ? 6 : 8, 0xffffffff, P(uint16_t, u, 0x1cb), 0);
            if (P(uint8_t, u, 0x2d) == 1)
                P(uint8_t, u, 0x2d) = 2;
        }
    }
    IsoUpdateRadarFogBitmap(g_iso, (uint32_t)-(I(int32_t, 0xd6f1) >> 1), (uint32_t)-(I(int32_t, 0xd6f5) >> 1),
                            I(int32_t, 0xd6f1) >> 1, I(int32_t, 0xd6f5) >> 1, (uint8_t)bit);
    SpriteRefreshRect(IP(void *, 0x181e), NULL);
}

/* 0x10091400: an ally's units are seen (when sharing sight, +0xd9d2): each of `player`'s
 * objects reveals around itself (radius 6, or 8 for types with +0x74 of 4 or more) and is
 * marked for redrawing. Not reached by a test. */
void __cdecl ally_fog_uncover(uint32_t player)
{
    str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x1014eb54), player);
    if (!I(int32_t, 0xd9d2))
        return;
    for (int32_t i = 0; i < I(int32_t, 0x1b43); i++) {
        int32_t id = IP(int32_t *, 0xd67a)[i];
        uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
        if (!id || !u || P(uint8_t, u, 0x14) != player)
            continue;
        iso_reveal(P(int16_t, u, 0x52), (uint32_t)(int32_t)P(int16_t, u, 0x54), player,
                   P(int32_t, PP(uint8_t *, u, 0x32), 0x74) < 4 ? 6 : 8, 0xffffffff, (uint16_t)id, 0);
        if (P(uint8_t, u, 0x2d) == 1)
            P(uint8_t, u, 0x2d) = 2;
    }
}

/* 0x10090120 (exported): with fog of war (+0x154) the 16 by 4 cells of sector `s` (from 128
 * up and left of its centre) lose their mask, and the screen is redrawn. Not reached by a
 * test. */
void __cdecl IsoUncoverSectorGridC(uint8_t *iso, int32_t s)
{
    g_iso_SET(iso);
    if (!I(int32_t, 0x154))
        return;
    int x, y, a, b;
    IsoGetSectorCoordinates(iso, s, &x, &y);
    x -= 0x80;
    y -= 0x80;
    uint32_t uy = (uint32_t)y;
    int32_t c = IsoSnapTilePosC(iso, &x, &uy, &a, &b);
    for (int row = 0; row < 0x10; row++) {
        for (int k = 0; k < 4; k++)
            PP(uint8_t *, IP(uint8_t *, 0x1960), 0x10)[c++] = 0;
        c += I(int32_t, 0x1a9c) - 4;
    }
    SpriteRefreshRect(IP(void *, ISO_HSL), 0);
}
