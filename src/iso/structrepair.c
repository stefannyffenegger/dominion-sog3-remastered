/* The game logic, 0x100ee418-0x100ee5e3 and 0x100ee92a-0x100eea00: setting up a structure's
 * repair, and the first segment of a bridge. */
#include "iso_core.h"
#include "repairicon.h"
#include "playerinfo.h"
#include "structcmd.h"
#include "power.h"
#include "structrepair.h"

#define ECON(u, off) P(uint32_t, PP(uint8_t *, IP(uint8_t *, 0x18ec), 0), (off) + P(int32_t, IP(uint8_t *, 0x18ec), 0x2c) * P(int32_t, u, 0xc) * 4)

static int32_t ftol(long double v) { return (int32_t)(int64_t)v; }

/* 0x100ee418: structure `id`'s repair is set up from its kind's economy row: the time +0xa4
 * (value 5, at least 1), the part already done +0xa8 (that much of its health share), the
 * men and materials that part stands for (+0xac, +0xb0 from values 3 and 4) and its health
 * (+0xb4); then its repair state is switched as +0x3e bit 1 says, and its animation too */
void __cdecl repair_setup(uint32_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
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
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    uint16_t k = id, prev = P(uint16_t, u, 0xf8);
    while (prev) {
        uint8_t *p = IPA(uint8_t *, ISO_UNITS, prev);
        if (!p)
            break;
        if (!P(int16_t, p, 0xf8))
            return k;
        k = P(uint16_t, p, 0xf8);
        prev = k;
    }
    return k;
}

#define UNITP(id) IPA(uint8_t *, ISO_UNITS, (id) & 0xffff)

/* 0x100ee870: whether any piece of the bridge from piece `id` on (linked by +0xf6) is being
 * repaired (+0x3e bit 0). Not reached by a test. */
int32_t __cdecl bridge_any_repairing(uint32_t id)
{
    uint8_t *u = UNITP(id);
    if (P(uint8_t, u, 0x3e) & 1)
        return 1;
    for (uint16_t k = P(uint16_t, u, 0xf6); k;) {
        uint8_t *p = IPA(uint8_t *, ISO_UNITS, k);
        if (!p)
            break;
        if (P(uint8_t, p, 0x3e) & 1)
            return 1;
        k = P(uint16_t, p, 0xf6);
    }
    return 0;
}

/* 0x100ee5e3: a bridge's repair switched (not while state 0x14 or 'O', nor for a single
 * piece): with `on` 0 and some piece repairing, every piece from the first stops (keeping
 * its automatic bit) with its icon; otherwise every piece set to repair (+0x3e bit 2) has
 * its repair set up. Not reached by a test. */
void __cdecl bridge_repair_toggle(uint32_t id, int32_t on)
{
    uint8_t *u = UNITP(id);
    if (!u || P(uint8_t, u, 0x147) == 0x14 || P(uint8_t, u, 0x147) == 'O' || (!P(int16_t, u, 0xf6) && !P(int16_t, u, 0xf8)))
        return;
    uint16_t first = bridge_first((uint16_t)id);
    if (!on && bridge_any_repairing(first)) {
        uint8_t *f = IPA(uint8_t *, ISO_UNITS, first);
        uint16_t k = P(uint16_t, f, 0xf6);
        struct_set_repair(id, 0, P(uint32_t, f, 0x3e) >> 1 & 1);
        repair_icon_set(first, P(uint32_t, f, 0x3e) >> 1 & 1, 0, 1);
        while (k) {
            uint8_t *p = IPA(uint8_t *, ISO_UNITS, k);
            if (!p)
                break;
            struct_set_repair(id, 0, P(uint32_t, p, 0x3e) >> 1 & 1);
            repair_icon_set(k, P(uint32_t, p, 0x3e) >> 1 & 1, 0, 1);
            k = P(uint16_t, p, 0xf6);
        }
        return;
    }
    uint8_t *f = IPA(uint8_t *, ISO_UNITS, first);
    uint16_t k = P(uint16_t, f, 0xf6);
    if (P(uint32_t, f, 0x3e) >> 2 & 1)
        repair_setup(first);
    while (k) {
        uint8_t *p = IPA(uint8_t *, ISO_UNITS, k);
        if (!p)
            break;
        if (P(uint32_t, p, 0x3e) >> 2 & 1)
            repair_setup(k);
        k = P(uint16_t, p, 0xf6);
    }
}

/* 0x1009f45e: the AI stops a unit's repair. Not reached by a test. */
void __cdecl ai_repair_stop(uint32_t id)
{
    if ((id & 0xffff) && UNITP(id))
        struct_set_repair(id, 0, 0);
}

/* 0x1009f2c2: the AI starts a damaged unit's repair (below its full health, not in states
 * 0x14 or 0x16, not repairing yet, its power counted): a bridge piece through the bridge,
 * others directly. Not reached by a test. */
void __cdecl ai_repair_start(uint32_t id)
{
    uint8_t *u;
    if (!(id & 0xffff) || !(u = UNITP(id)))
        return;
    if (P(int16_t, u, 0xd6) >= (int16_t)unit_max_health(u, 0) || P(uint8_t, u, 0x147) == 0x14 || P(uint8_t, u, 0x147) == 0x16 ||
        (P(uint8_t, u, 0x3e) & 1) || !power_unit_counts(u))
        return;
    if (P(int32_t, u, 0x10) < 0x88 || P(int32_t, u, 0x10) > 0x9f)
        repair_setup(id);
    else
        bridge_repair_toggle(id, 1);
}

/* 0x100eea00: a bridge's automatic repair (+0x3e bit 1) set to `on` along its pieces from the
 * first; switched off, a piece stops repairing (bit 0) with its icon; the repair switch is
 * told for the clicked piece each time (as the original). Not reached by a test. */
void __cdecl unit_auto_repair_anim(uint32_t id, uint32_t on)
{
    uint16_t first = bridge_first((uint16_t)id);
    uint8_t *p = IPA(uint8_t *, ISO_UNITS, first);
    uint16_t next = P(uint16_t, p, 0xf6);
    uint16_t k = first;
    for (;;) {
        P(uint32_t, p, 0x3e) = (P(uint32_t, p, 0x3e) & 0xfffffffd) | (on & 1) << 1;
        if (!(P(uint32_t, p, 0x3e) >> 1 & 1)) {
            P(uint32_t, p, 0x3e) &= ~1u;
            repair_icon_set(k, P(uint32_t, p, 0x3e) >> 1 & 1, 0, 1);
        }
        struct_set_repair(id, P(uint32_t, p, 0x3e) & 1, P(uint32_t, p, 0x3e) >> 1 & 1);
        if (!next || !(p = IPA(uint8_t *, ISO_UNITS, next)))
            break;
        k = next;
        next = P(uint16_t, p, 0xf6);
    }
}
