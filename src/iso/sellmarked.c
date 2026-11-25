/* The game logic, 0x1003a24e-0x1003a42e: selling the units marked for sale (bit 31 of their
 * flags), one every fifth movement tick while iso+0xd94a is set. */
#include "iso_core.h"
#include "sellmarked.h"

#define IsoSendSellUnitRequest ORIG(int32_t(__stdcall *)(uint8_t *, uint32_t), 0x10043010)
#define unit_is_local ORIG(int(__cdecl *)(uint32_t), 0x10010a60)

/* 0x1003a24e: asks to sell the next marked unit of this player, from the end of the unit
 * list, and returns 1. A Main Plant (+0xc 0x50-0x53) waits until no other is left; then it
 * is sold, the marking ends and the result is 0. */
uint32_t __cdecl sell_marked(void)
{
    int32_t i = I(int32_t, ISO_UNIT_COUNT) - 1;
    uint16_t plant = 0;
    if (!I(int32_t, 0xd94a))
        return 0;
    for (; i >= 0; i--) {
        uint16_t id = (uint16_t)I(uint32_t *, ISO_UNIT_LIST)[i];
        uint8_t *u;
        if (!id || !(u = iso_unit(id)))
            continue;
        if (I(int32_t, 0x175) && !unit_is_local(id))
            continue;
        if (!(P(uint32_t, u, U_FLAGS) >> 31))
            continue;
        if (P(int32_t, u, U_ID_TYPE) >= 0x50 && P(int32_t, u, U_ID_TYPE) <= 0x53) {
            plant = id;
            continue;
        }
        if (IsoSendSellUnitRequest(g_iso, id)) {
            P(uint32_t, iso_unit(id), U_FLAGS) &= 0x7fffffff;
            return 1;
        }
    }
    if (plant && IsoSendSellUnitRequest(g_iso, plant))
        P(uint32_t, iso_unit(plant), U_FLAGS) &= 0x7fffffff;
    I(int32_t, 0xd94a) = 0;
    return 0;
}
