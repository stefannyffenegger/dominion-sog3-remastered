/* The game logic, 0x100f4167-0x100f4430: whether a unit can be selected, whether it is being repaired. */
#include "iso_core.h"
#include "structrepair.h"
#include "unitselectable.h"


/* a mobile unit (below type 0x40) always, a structure once it stands (poses 1-3) */
static int standing(uint8_t *u)
{
    uint8_t pose = P(uint8_t, u, 0x147);
    return P(int32_t, u, 0xc) < 0x40 || pose == 1 || pose == 2 || pose == 3;
}

/* 0x100f4167: whether unit `id` can be selected. A wall piece must be linked (+0xf6 or
 * +0xf8), and every piece of its chain must stand */
int32_t __cdecl unit_selectable(uint32_t id)
{
    void *units = IP(uint8_t **, ISO_UNITS); /* (an array of 4-byte pointers) */
    uint8_t *u = PTR32_AT(uint8_t *, units, id & 0xffff);
    if (!u)
        return 0;
    if (P(int32_t, u, 0xc) < 0x88 || P(int32_t, u, 0xc) > 0x9f)
        return standing(u);
    if (!P(uint16_t, u, 0xf6) && !P(uint16_t, u, 0xf8))
        return 0;
    for (uint16_t w = bridge_first(id); w; w = P(uint16_t, u, 0xf6)) {
        u = IPA(uint8_t *, ISO_UNITS, w);
        if (!u || !standing(u))
            return 0;
    }
    return 1;
}

/* 0x100f4301: whether unit `id` is being repaired (+0x3e bit 2); for a bridge (types
 * 0x88-0x9f with a segment before or after it, +0xf6/+0xf8) whether any of its segments
 * is, from the first (`bridge_first`) on along +0xf6. 0 for no unit or a missing segment */
uint32_t __cdecl unit_repairing(uint16_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    if (!u)
        return 0;
    if (P(int32_t, u, 0xc) < 0x88 || P(int32_t, u, 0xc) > 0x9f || (!P(uint16_t, u, 0xf6) && !P(uint16_t, u, 0xf8)))
        return P(uint32_t, u, 0x3e) >> 2 & 1;
    for (uint16_t k = bridge_first(id); k; k = P(uint16_t, u, 0xf6)) {
        u = IPA(uint8_t *, ISO_UNITS, k);
        if (!u)
            return 0;
        if (P(uint32_t, u, 0x3e) >> 2 & 1)
            return 1;
    }
    return 0;
}
