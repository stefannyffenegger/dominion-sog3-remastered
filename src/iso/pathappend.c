/* The game logic, 0x100d4e05-0x100d559a: adding a list of path nodes to a unit's path, and
 * putting a node or a list in another's place. */
#include "iso_core.h"
#include "pathappend.h"
#include "pathlink.h"
#include "tilepos.h"
#include "threatmap.h"
#include "pathnodes.h"

#define NEXT(k) P(int16_t, IP(uint8_t *, 0x1984) + (k) * 0x12, 0xe)

/* 0x100d4e05: appends the node list `list` to the end of unit `id`'s second path (+0x119).
 * The list's last node takes over what the path's last node led to. Returns 0 without a unit */
int32_t __cdecl path_append(uint32_t id, int32_t list)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (!u)
        return 0;
    int32_t tail = list;
    while (NEXT(tail) > 0)
        tail = NEXT(tail);
    if (P(int16_t, u, 0x119) > 0) {
        int32_t last = P(int16_t, u, 0x119);
        while (NEXT(last) > 0)
            last = NEXT(last);
        vector_link(tail, NEXT(last), 1);
        vector_link(last, list, 1);
    } else {
        vector_link(tail, P(int16_t, u, 0x119), 1);
        P(int16_t, u, 0x119) = (int16_t)list;
    }
    return 1;
}

/* 0x100d4f51: node `k` takes the place of node `at` (or of the first) in unit `id`'s saved
 * path (+0x119; +0x11b follows), keeping its bit 6; `at` gives up its cell's mark (unless
 * its bit 9) while +0xe113 is set, and is freed. Without a saved path `k` is added as a
 * path of its own. 0 when `at` is not on the path */
int32_t __cdecl path_after(uint32_t id, int32_t at, int32_t k)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (!u)
        return 0;
    if (P(int16_t, u, 0x119) < 1)
        return path_append(id, k);
    if (at < 1)
        at = P(int16_t, u, 0x119);
    uint8_t *va = IP(uint8_t *, 0x1984) + at * 0x12, *vk = IP(uint8_t *, 0x1984) + k * 0x12;
    P(uint16_t, vk, 0xa) = (uint16_t)((P(uint16_t, va, 0xa) >> 6 & 1) << 6 | (P(uint16_t, vk, 0xa) & 0xffbf));
    vector_link(k, NEXT(at), 1);
    if (P(int16_t, u, 0x119) == at) {
        P(int16_t, u, 0x119) = (int16_t)k;
    } else {
        int32_t b = P(int16_t, u, 0x119);
        while (b > 0 && NEXT(b) != at)
            b = NEXT(b);
        if (b < 0)
            return 0;
        vector_link(b, k, 1);
    }
    if (P(int16_t, u, 0x11b) == at)
        P(int16_t, u, 0x11b) = (int16_t)k;
    if (I(int32_t, 0xe113)) {
        int x = P(int16_t, va, 4), a, c;
        uint32_t y = (uint32_t)P(int16_t, va, 6);
        int32_t cell = IsoVTilePosC(g_iso, &x, &y, &a, &c);
        if (!(P(uint16_t, va, 0xa) >> 9 & 1))
            occ_cell_lower(cell, 1);
    }
    vector_free((uint32_t)at);
    return 1;
}

/* the node `k` gives up its cell's mark (unless its bit 9) while +0xe113 is set; nodes
 * below 1 are read as they are, as the original does */
static void node_unmark(int16_t k)
{
    if (!I(int32_t, 0xe113))
        return;
    uint8_t *v = IP(uint8_t *, 0x1984) + k * 0x12;
    int x = P(int16_t, v, 4), a, c;
    uint32_t y = (uint32_t)P(int16_t, v, 6);
    int32_t cell = IsoVTilePosC(g_iso, &x, &y, &a, &c);
    if (!(P(uint16_t, v, 0xa) >> 9 & 1))
        occ_cell_lower(cell, 1);
}

/* 0x100d51bb: unit `id`'s saved path (+0x119) from node `at` (or its first) is replaced by
 * the list `list`: the nodes from `at` on that are marked as stops (bit 0) and the one after
 * them are dropped (their cells unmarked, freed; +0x11b moves to `list` when it was one of
 * them), and the rest of the old path is joined after `list`'s end. Without a saved path,
 * or with `at` not on it, `list` is added as a path of its own */
int32_t __cdecl path_put_after(uint32_t id, int32_t at, int32_t list)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    int16_t prev = -1, k, n;
    int32_t was_current = 0;
    if (!u)
        return 0;
    if (P(int16_t, u, 0x119) < 1)
        return path_append(id, list);
    k = at < 1 ? P(int16_t, u, 0x119) : (int16_t)at;
    n = P(int16_t, u, 0x119);
    while (n != k) {
        prev = n;
        n = NEXT(n);
        if (n < 1)
            break;
    }
    if (n < 1)
        return path_append(id, list);
    while (k > 0 && (P(uint16_t, IP(uint8_t *, 0x1984) + k * 0x12, 0xa) & 1)) {
        n = NEXT(k);
        if (P(int16_t, u, 0x11b) == k)
            was_current = 1;
        node_unmark(k);
        vector_free((uint16_t)k);
        k = n;
    }
    n = k < 1 ? -1 : NEXT(k);
    if (P(int16_t, u, 0x11b) == k)
        was_current = 1;
    node_unmark(k);
    if (k > 0)
        vector_free((uint16_t)k);
    k = (int16_t)list;
    if (prev < 1)
        P(int16_t, u, 0x119) = k;
    else
        vector_link(prev, list, 1);
    if (was_current)
        P(int16_t, u, 0x11b) = k;
    while (NEXT(k) > 0)
        k = NEXT(k);
    vector_link(k, n, 1);
    return 1;
}
