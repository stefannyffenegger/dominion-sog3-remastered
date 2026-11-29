/* The game logic, 0x100ee418-0x100ee5e3 and 0x100ee92a-0x100eea00: setting up a structure's
 * repair, and the first segment of a bridge. */
#include "iso_core.h"
#include "repairicon.h"
#include "playerinfo.h"
#include "structcmd.h"
#include "structrepair.h"

#define ECON(u, off) P(uint32_t, P(uint8_t *, I(uint8_t *, 0x18ec), 0), (off) + P(int32_t, I(uint8_t *, 0x18ec), 0x2c) * P(int32_t, u, 0xc) * 4)

static int32_t ftol(long double v) { return (int32_t)(int64_t)v; }

/* 0x100ee418: structure `id`'s repair is set up from its kind's economy row: the time +0xa4
 * (value 5, at least 1), the part already done +0xa8 (that much of its health share), the
 * men and materials that part stands for (+0xac, +0xb0 from values 3 and 4) and its health
 * (+0xb4); then its repair state is switched as +0x3e bit 1 says, and its animation too */
void __cdecl repair_setup(uint32_t id)
{
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id & 0xffff];
    if (!u)
        return;
    double share = (double)((long double)P(int16_t, u, 0xd6) / (long double)(int16_t)unit_max_health(u, 0));
    P(uint32_t, u, 0xa4) = ECON(u, 0x14);
    if (!P(uint32_t, u, 0xa4))
        P(uint32_t, u, 0xa4) = 1;
    P(int32_t, u, 0xa8) = ftol((long double)P(uint32_t, u, 0xa4) * share);
    P(uint32_t, u, 0xac) = (ECON(u, 0xc) * P(uint32_t, u, 0xa8)) / P(uint32_t, u, 0xa4);
    P(uint32_t, u, 0xb0) = (ECON(u, 0x10) * P(uint32_t, u, 0xa8)) / P(uint32_t, u, 0xa4);
    P(uint32_t, u, 0xb4) = ((uint32_t)(int32_t)(int16_t)unit_max_health(u, 0) * P(uint32_t, u, 0xa8)) / P(uint32_t, u, 0xa4);
    struct_set_repair(id, 1, P(uint32_t, u, 0x3e) >> 1 & 1);
    repair_icon_set((uint16_t)id, P(uint32_t, u, 0x3e) >> 1 & 1, 1, 1);
}

/* 0x100ee92a: the first segment of the bridge `id` belongs to (following +0xf8 back). From
 * the second segment it returns that segment itself: the walk returns the id it came from
 * when the one before has no link back */
uint16_t __cdecl bridge_first(uint16_t id)
{
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
    uint16_t k = id, prev = P(uint16_t, u, 0xf8);
    while (prev) {
        uint8_t *p = I(uint8_t **, ISO_UNITS)[prev];
        if (!p)
            break;
        if (!P(int16_t, p, 0xf8))
            return k;
        k = P(uint16_t, p, 0xf8);
        prev = k;
    }
    return k;
}
