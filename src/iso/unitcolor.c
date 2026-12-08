/* The game logic, 0x100b1a78-0x100b1dcb: a unit's colours. A sprite's colour map comes from
 * the colour tables (0x10140e70, 0x400 bytes each), by the player's colour and the kind
 * (0x10140e98, 8 colours per kind); a structure's extra objects can use the tables at
 * 0x10140e78 (look 2) and 0x10140e88 (look 3). A negative entry means no map (in a network
 * game the neutral one at 0x101424d8). */
#include "iso_core.h"
#include "healthbar.h"
#include "vehcargo.h"
#include "unitcolor.h"

#define OBJ_SPRITE(k) PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), P(uint32_t, IP(uint8_t *, 0x192c), (k) * 0x12)), 1)

/* 0x100b1a78, "IsoInGameChangeUnitColor": recolours a unit for colour `color`, with its
 * health bar, and a structure's (kinds 0x40-0x9f) objects: +0x1c, and +0x20 and +0x24 (not
 * for bridges) in look `look`. Marks it for redrawing (+0x2d = 2) */
void __stdcall unit_color_change(uint8_t *iso, uint32_t id, uint32_t color, int32_t look)
{
    g_iso_SET(iso);
    DebugStr((const char *)ORIG_PTR(0x10157fd4), id, color);
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    if (!u)
        return;
    int32_t kind = P(int32_t, u, 0xc);
    int32_t building = kind > 0x3f && kind < 0xa0;
    int32_t bridge = P(int32_t, u, 0x10) >= 0x88 && P(int32_t, u, 0x10) <= 0x9f;
    sprite_color_set(P(uint32_t, u, 4), (uint8_t)color, kind, 0, 0);
    if (P(uint8_t, u, 0x2e))
        unit_health_bar(id, 0);
    if (building && P(int32_t, u, 0x1c) >= 0)
        sprite_color_set(PTR32_VAL(OBJ_SPRITE(P(int32_t, u, 0x1c))), (uint8_t)color, P(int32_t, u, 0xc), 0, 0);
    if (P(int32_t, u, 0xc) > 0x3f && P(int32_t, u, 0xc) < 0xa0 && P(int32_t, u, 0x20) >= 0 && !bridge)
        sprite_color_set(PTR32_VAL(OBJ_SPRITE(P(int32_t, u, 0x20))), (uint8_t)color, P(int32_t, u, 0xc), 1, look);
    if (P(int32_t, u, 0xc) > 0x3f && P(int32_t, u, 0xc) < 0xa0 && P(int32_t, u, 0x24) >= 0 && !bridge)
        sprite_color_set(PTR32_VAL(OBJ_SPRITE(P(int32_t, u, 0x24))), (uint8_t)color, P(int32_t, u, 0xc), 1, look);
    P(uint8_t, u, 0x2d) = 2;
}

/* 0x100b1ce0: sets a sprite's colour map for colour `color` and kind `kind`; an extra object
 * (`extra`) in look 2 or 3 uses that look's table instead */
void __cdecl sprite_color_set(uint32_t s, uint32_t color, int32_t kind, int32_t extra, int32_t look)
{
    uint8_t c = (uint8_t)color;
    int16_t map = G(int16_t, 0x10140e98 + c * 2 + kind * 0x10);
    if (extra) {
        if (look == 2)
            map = G(int16_t, 0x10140e78 + c * 2);
        else if (look == 3)
            map = G(int16_t, 0x10140e88 + c * 2);
    }
    if (map >= 0)
        SpriteSetColorMap(IP(void *, 0x181e), (void *)(uintptr_t)s, map * 0x400 + G(uint32_t, 0x10140e70));
    else if (I(int32_t, 0x175))
        SpriteSetColorMap(IP(void *, 0x181e), (void *)(uintptr_t)s, PTR32_VAL(ORIG_PTR(0x101424d8)));
    else
        SpriteSetColorMap(IP(void *, 0x181e), (void *)(uintptr_t)s, 0);
}


/* 0x100b18a7 (IsoInGameChangeColor, stdcall): `player`'s colour (+0x1ba2) set: -1 picks 3
 * (or, when it is 3 already, as for any other negative value: 0 for the local player, 1 for
 * its allies, 2 for the rest); every object of the player takes it. Not reached by a test.
 * (Our callers declared it cdecl before part 447; it pops its arguments.) */
void __stdcall change_colour(uint8_t *iso, uint32_t player, int32_t colour)
{
    g_iso_SET(iso);
    DebugStr((const char *)ORIG_PTR(0x10157fb8), player, colour);
    int32_t c = colour;
    if (colour == -1 && I(int32_t, player * ISO_PLAYER_SIZE + 0x1ba2) != 3) {
        c = 3;
    } else if (colour < 0) {
        uint32_t me = I(uint32_t, 0x1b65);
        if (me == player)
            c = 0;
        else if (1u << (me & 0x1f) & I(uint8_t, player * ISO_PLAYER_SIZE + 0x1ba0))
            c = 1;
        else
            c = 2;
    }
    I(int32_t, player * ISO_PLAYER_SIZE + 0x1ba2) = c;
    for (int32_t i = 0; i < I(int32_t, 0x1b43); i++) {
        uint32_t id = IP(uint32_t *, 0xd67a)[i];
        uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
        if (u && P(uint8_t, u, 0x14) == player)
            unit_color_change(g_iso, id, (uint32_t)c, I(uint8_t, P(uint8_t, u, 0x14) * ISO_PLAYER_SIZE + 0x1b9f));
    }
}

/* 0x10070c3b (exported): in a network game, switches the colour mode (+0xe098). Off: the
 * players of each side (+0x2fc7 bit 9, side +0x1b9f) get two fixed colours (side 0: 2 and
 * 4, side 2: 0 and 6, side 3: 1 and 5, side 1: 7 and 3), the others the free ones in turn.
 * On: the local player is colour 0, its allies (+0x1ba0) 1, everyone else 2. Each player's
 * colour (+0x1ba2) is changed in the game, and the radar redrawn. Not reached by a test. */
void __cdecl IsoTogglePlayerColorModeC(uint8_t *iso)
{
    g_iso_SET(iso);
    if (!I(int32_t, 0x175))
        return;
    I(uint8_t, 0xe098) = !I(uint8_t, 0xe098);
    int32_t colour[8], used[9] = {0};
    if (!I(uint8_t, 0xe098)) {
        static const uint8_t sides[4] = {0, 2, 3, 1};
        static const int32_t picks[4][2] = {{2, 4}, {0, 6}, {1, 5}, {7, 3}};
        for (int i = 0; i < 8; i++)
            colour[i] = -1;
        for (int k = 0; k < 4; k++)
            for (int p = 0, n = 0; p < 8 && n < 2; p++)
                if ((I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7) >> 9 & 1) && I(uint8_t, p * ISO_PLAYER_SIZE + 0x1b9f) == sides[k]) {
                    colour[p] = picks[k][n++];
                    used[colour[p]] = 1;
                }
        int32_t next = 0;
        for (int p = 0; p < 8; p++)
            if (colour[p] == -1) {
                while (next < 8 && used[next])
                    next++;
                colour[p] = next;
                used[next] = 1;
            }
    } else {
        int32_t me = I(int32_t, 0x1b65);
        for (int p = 0; p < 8; p++)
            colour[p] = me == p ? 0 : (1 << p & I(uint8_t, me * ISO_PLAYER_SIZE + 0x1ba0)) ? 1 : 2;
    }
    for (int p = 0; p < 8; p++) {
        I(int32_t, p * ISO_PLAYER_SIZE + 0x1ba2) = colour[p];
        change_colour(g_iso, (uint32_t)p, colour[p]);
    }
    radar_redraw_wells();
}
