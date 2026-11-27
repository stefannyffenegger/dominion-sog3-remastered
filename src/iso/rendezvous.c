/* The game logic, from the AI's terrain analysis (0x1004a5d1-0x1004ba60): who holds a
 * sector, the nearest key terrain a player holds, and a safe place to meet. */
#include "iso_core.h"
#include "rendezvous.h"
#include "terrain.h"

#define ai_timing_start ORIG(void(__cdecl *)(void), 0x10096250)
#define ai_timing_log ORIG(void(__cdecl *)(int, const char *, uint32_t), 0x1009626b)
#define crt_sqrt ORIG(long double(__cdecl *)(double), 0x100f4dd0)
#define list_first ORIG(int32_t *(__cdecl *)(void *), 0x100ca0a9)
#define list_next ORIG(int32_t *(__cdecl *)(void *, void *), 0x100ca1c8)
#define ta_kts G(void *, 0x10139e84) /* list of key terrains: type, sector, value */
#define SECTOR(s) (I(uint8_t *, 0xc2eb) + (s) * 0x1e) /* the sector records */
#define UNIT(id) (I(uint8_t **, 0xd656)[id])
#define KT_TYPE_SKIPPED 2

/* 0x1004a5d1: the strength of the player's units in the sector less that of the other
 * players' units the player can see there (by unit type, the type table's value at +0xec) */
int32_t __cdecl sector_balance(int32_t sector, uint8_t player)
{
    int32_t own = 0, other = 0;
    uint16_t id = P(uint16_t, SECTOR(sector), 2);
    while (id) {
        uint8_t *u = UNIT(id);
        if (u && (P(uint8_t, u, 0x2f) & (1u << (player & 0x1f)))) {
            uint8_t *types = I(uint8_t *, 0x197c);
            int32_t value = P(int32_t, *(uint8_t **)types,
                              (P(int32_t, UNIT(id), 0xc) * P(int32_t, types, 0x2c)) * 4 + 0xec);
            if (P(uint8_t, u, 0x14) == player)
                own += value;
            else
                other += value;
        }
        id = u ? P(uint16_t, u, 0x393) : 0;
    }
    return own - other;
}

/* 0x1004a6f2: the player's units are at least as strong in the sector as those it sees */
int32_t __cdecl sector_held(int32_t sector, uint8_t player)
{
    return sector_balance(sector, player) >= 0;
}

/* 0x1004a72e: the player's bit in the sector's flags (+0x1c) */
uint32_t __cdecl sector_flag(int32_t sector, uint8_t player)
{
    return P(uint8_t, SECTOR(sector), 0x1c) & (1u << (player & 0x1f));
}

/* 0x1004a772: the sector of the nearest key terrain the unit's owner holds (flagged, held,
 * not of type 2). The unit's own sector is returned at once unless `elsewhere`, which skips
 * it. Distance is from the unit's +0x52/+0x54 to the sector's row and column, and only
 * distances 1-10000 count. -1 when there is none */
int32_t __cdecl kt_nearest_held(uint16_t id, int32_t elsewhere)
{
    if (!ta_kts)
        return -1;
    uint8_t *u = UNIT(id);
    if (!id || !u) {
        DebugStr((const char *)ORIG_PTR(0x1013a2e0)); /* "ERROR: ta_getNearestFriendlyKT: ..." */
        return -1;
    }
    int32_t here = P(int16_t, u, 0x1a1);
    int32_t *best = NULL, best_d = 10000;
    for (int32_t *k = list_first(ta_kts); k; k = list_next(ta_kts, k)) {
        int32_t s = k[1];
        if (!sector_flag(s, P(uint8_t, u, 0x14)) || k[0] == KT_TYPE_SKIPPED ||
            !sector_held(s, P(uint8_t, u, 0x14)))
            continue;
        if (s == here) {
            if (!elsewhere)
                return here;
            continue;
        }
        int32_t d = sector_distance(P(int16_t, u, 0x52), P(int16_t, u, 0x54), (uint32_t)s);
        if (d > 0 && d <= best_d) {
            best_d = d;
            best = k;
        }
    }
    return best ? best[1] : -1;
}

/* 0x1004b802: the sector if its count (+0) is below `limit`, otherwise the first of its eight
 * neighbours (+6) that is; -1 when none is */
int32_t __cdecl sector_with_room(int32_t sector, uint32_t limit)
{
    if (sector <= -1)
        return -1;
    uint16_t *r = (uint16_t *)SECTOR(sector);
    if (!r)
        return -1;
    if (limit > r[0])
        return sector;
    for (int i = 0; i < 8; i++) {
        int32_t n = (int16_t)r[3 + i];
        if (n <= -1)
            continue;
        uint16_t *nr = (uint16_t *)SECTOR(n);
        uint32_t count = nr ? nr[0] : 0;
        if (limit > count)
            return n;
    }
    return -1;
}

/* 0x1004b905: where the unit's group can meet: a sector with room at the nearest key terrain
 * its owner holds, or at the unit's own sector; `kt_first` says which is tried first. When
 * the first try is the unit's sector and there is no held key terrain, the unit's sector */
int32_t __cdecl pick_rendezvous(int32_t id, int32_t kt_first, uint32_t limit)
{
    ai_timing_start();
    int32_t r;
    uint8_t *u = UNIT(id);
    if (kt_first) {
        r = sector_with_room(kt_nearest_held((uint16_t)id, 1), limit);
        if (r <= -1)
            r = sector_with_room(P(int16_t, u, 0x1a1), limit);
    } else {
        r = sector_with_room(P(int16_t, u, 0x1a1), limit);
        if (r <= -1) {
            int32_t s = kt_nearest_held((uint16_t)id, 1);
            r = s <= -1 ? P(int16_t, u, 0x1a1) : sector_with_room(s, limit);
        }
    }
    ai_timing_log(0x10, (const char *)ORIG_PTR(0x1013a4e8), 0); /* "pickSafeRendezvous - " */
    return r;
}

/* 0x1004ba60: the distance from (a, b) to the sector's row and column, rounded down */
int32_t __cdecl sector_distance(int32_t a, int32_t b, uint32_t sector)
{
    int32_t row = (int32_t)(sector >> (I(uint8_t, 0xc2f5) & 0x1f));
    int32_t col = (int32_t)((I(uint16_t, 0xc2fd) - 1u) & sector);
    uint32_t db = (uint32_t)(b - col), da = (uint32_t)(a - row);
    uint32_t sq = db * db + da * da; /* loaded as an unsigned 64-bit value */
    return (int32_t)(int64_t)crt_sqrt((double)sq);
}
