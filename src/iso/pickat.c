/* The game logic, 0x1005c64d-0x1005c899: a refinery under a point, a group's middle.
 * Not reached by a test. */
#include "iso_core.h"
#include "pickat.h"
#include "imports.h"

#define sprite_bounds ((void(__stdcall *)(void *, void *, void *))imp_SpriteGetBounds) /* SpriteGetBounds */

/* 0x1005c64d: the first of `player`'s refineries (types 100-103; with `pad_only` only
 * those with +0x3e bit 11) whose sprite's bounds (stored at +0xc6) hold the point; 0
 * (the original returns its game state pointer's upper half above the 0) */
uint16_t __cdecl refinery_at(int32_t x, int32_t y, uint32_t player, int32_t pad_only)
{
    for (int32_t i = 0; i < I(int32_t, 0x1b43); i++) {
        int32_t id = IP(int32_t *, 0xd67a)[i];
        uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
        if (!u || P(uint8_t, u, 0x14) != player || P(int32_t, u, 0xc) < 100 || P(int32_t, u, 0xc) >= 0x68)
            continue;
        if (pad_only && !(P(uint32_t, u, 0x3e) >> 11 & 1))
            continue;
        sprite_bounds(IP(void *, 0x181e), PP(void *, u, 4), u + 0xc6);
        if (P(int32_t, u, 0xc6) <= x && x < P(int32_t, u, 0xce) && P(int32_t, u, 0xca) <= y && y < P(int32_t, u, 0xd2))
            return (uint16_t)id;
    }
    return 0;
}

/* 0x1005c77a: the middle of group `group`'s units (+0x1b23 count, +0x193c ids; aircraft,
 * types 0x30-0x37, left out with `no_aircraft`), and how many counted (0: middle 0, 0) */
int32_t __cdecl group_middle(int32_t *x, int32_t *y, int32_t group, int32_t no_aircraft)
{
    int32_t n = 0, sx = 0, sy = 0;
    for (int32_t i = 0; i < I(int32_t, 0x1b23 + group * 4); i++) {
        uint16_t id = IP(uint16_t *, 0x193c + group * 4)[i];
        uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
        if (!id || !u || (no_aircraft && P(int32_t, u, 0xc) >= 0x30 && P(int32_t, u, 0xc) <= 0x37))
            continue;
        sx += P(int16_t, u, 0x52);
        sy += P(int16_t, u, 0x54);
        n++;
    }
    if (!n) {
        *x = 0;
        *y = 0;
    } else {
        *x = sx / n;
        *y = sy / n;
    }
    return n;
}
