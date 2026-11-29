/* The game logic, 0x100b1a78-0x100b1dcb: a unit's colours. A sprite's colour map comes from
 * the colour tables (0x10140e70, 0x400 bytes each), by the player's colour and the kind
 * (0x10140e98, 8 colours per kind); a structure's extra objects can use the tables at
 * 0x10140e78 (look 2) and 0x10140e88 (look 3). A negative entry means no map (in a network
 * game the neutral one at 0x101424d8). */
#include "iso_core.h"
#include "healthbar.h"
#include "unitcolor.h"

#define OBJ_SPRITE(k) ((void **)RtGetResource(I(void *, ISO_APP), P(uint32_t, I(uint8_t *, 0x192c), (k) * 0x12)))[1]

/* 0x100b1a78, "IsoInGameChangeUnitColor": recolours a unit for colour `color`, with its
 * health bar, and a structure's (kinds 0x40-0x9f) objects: +0x1c, and +0x20 and +0x24 (not
 * for bridges) in look `look`. Marks it for redrawing (+0x2d = 2) */
void __stdcall unit_color_change(uint8_t *iso, uint32_t id, uint32_t color, int32_t look)
{
    g_iso = iso;
    DebugStr((const char *)ORIG_PTR(0x10157fd4), id, color);
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
    if (!u)
        return;
    int32_t kind = P(int32_t, u, 0xc);
    int32_t building = kind > 0x3f && kind < 0xa0;
    int32_t bridge = P(int32_t, u, 0x10) >= 0x88 && P(int32_t, u, 0x10) <= 0x9f;
    sprite_color_set(P(uint32_t, u, 4), (uint8_t)color, kind, 0, 0);
    if (P(uint8_t, u, 0x2e))
        unit_health_bar(id, 0);
    if (building && P(int32_t, u, 0x1c) >= 0)
        sprite_color_set((uint32_t)OBJ_SPRITE(P(int32_t, u, 0x1c)), (uint8_t)color, P(int32_t, u, 0xc), 0, 0);
    if (P(int32_t, u, 0xc) > 0x3f && P(int32_t, u, 0xc) < 0xa0 && P(int32_t, u, 0x20) >= 0 && !bridge)
        sprite_color_set((uint32_t)OBJ_SPRITE(P(int32_t, u, 0x20)), (uint8_t)color, P(int32_t, u, 0xc), 1, look);
    if (P(int32_t, u, 0xc) > 0x3f && P(int32_t, u, 0xc) < 0xa0 && P(int32_t, u, 0x24) >= 0 && !bridge)
        sprite_color_set((uint32_t)OBJ_SPRITE(P(int32_t, u, 0x24)), (uint8_t)color, P(int32_t, u, 0xc), 1, look);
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
        SpriteSetColorMap(I(void *, 0x181e), (void *)s, map * 0x400 + G(uint32_t, 0x10140e70));
    else if (I(int32_t, 0x175))
        SpriteSetColorMap(I(void *, 0x181e), (void *)s, (uint32_t)ORIG_PTR(0x101424d8));
    else
        SpriteSetColorMap(I(void *, 0x181e), (void *)s, 0);
}
