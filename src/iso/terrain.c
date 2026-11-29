/* The game logic, the AI's terrain analysis (0x10048270-0x1004ba60). It finds corridors,
 * key terrain ("KT"), areas of approach ("AOA") and base locations on the sector grid. The shipped missions describe their
 * AOAs and key terrain in the scenario instead, so the analysis itself is not reached by
 * the tests: when the scenario loader starts it, the sector grid is not set up yet, and
 * it stops at once. Not reached by a test beyond that stop. */
#include "iso_core.h"
#include "terrain.h"
#include "paths.h"
#include "sound.h"
#include "tilepos.h"
#include "rendezvous.h"

/* the list library (0x100c9cf0-0x100ca30a), not rewritten yet */
#define list_add ORIG(void *(__cdecl *)(void *, int, int, void *, int), 0x100c9cf0)
#define list_remove ORIG(void(__cdecl *)(void *, void *), 0x100c9efd)
#define list_first ORIG(void *(__cdecl *)(void *), 0x100ca0a9)
#define list_next ORIG(void *(__cdecl *)(void *, void *), 0x100ca1c8)
#define list_new ORIG(void *(__cdecl *)(void), 0x100ca2b9)
#define list_free ORIG(void(__cdecl *)(void *), 0x100ca30a)
#define orig_memset ORIG(void *(__cdecl *)(void *, int, uint32_t), 0x100f4c10)
#define crt_abs ORIG(int32_t(__cdecl *)(int32_t), 0x100f4f80)
#define g_strlen ORIG(uint32_t(__cdecl *)(const char *), 0x100f5750)

/* the analysis' state, in the original's data */
#define ta_cols G(uint32_t, 0x10139e60)   /* the sector grid's width; 0: not set up */
#define ta_cells G(uint32_t, 0x10139e64)  /* sectors in all */
#define ta_given G(int32_t, 0x10139e68)   /* AOAs the scenario gave */
#define ta_near G(int32_t, 0x10139e6c)    /* how close two key terrains count as one */
#define ta_area G(int32_t, 0x10139e70)
#define ta_corridor G(uint32_t, 0x10139e74)
#define ta_min G(int32_t, 0x10139e78)
#define ta_done G(int32_t, 0x10139e7c)
#define ta_aoas G(void *, 0x10139e80)     /* list of AOAs (0x24 bytes) */
#define ta_kts G(void *, 0x10139e84)      /* list of key terrains (0xc bytes) */

#define SECTOR_ROW(s) ((uint32_t)(s) >> (I(uint8_t, 0xc2f5) & 0x1f))
#define SECTOR_COL(s) ((I(uint16_t, 0xc2fd) - 1u) & (uint32_t)(s))

/* 0x10049720 (Ghidra's library match "AfxResetMsgCache" is wrong): clears a 0x800-byte
 * table */
void __cdecl ta_clear_table(void)
{
    orig_memset(ORIG_PTR(0x1017bcf8), 0, 0x800);
}

/* 0x10049f66 */
int32_t __cdecl aoa_free(void **aoa)
{
    if (*aoa)
        list_free(*aoa);
    list_remove(ta_aoas, aoa);
    return 1;
}

/* 0x10048bf2 */
void __cdecl ta_free(void)
{
    if (ta_aoas) {
        void **a = list_first(ta_aoas);
        while (a) {
            void **next = list_next(ta_aoas, a);
            aoa_free(a);
            a = next;
        }
        list_free(ta_aoas);
        ta_aoas = NULL;
    }
    if (ta_kts) {
        list_free(ta_kts);
        ta_kts = NULL;
    }
    ta_done = 0;
    ta_given = 0;
    ta_cols = 0;
    ta_cells = 0;
}

/* 0x1004844c: the sizes the analysis works with, from the sector grid */
void __cdecl ta_init(void)
{
    ta_free();
    if (!I(uint16_t, 0xc2fd)) {
        DebugStr((const char *)ORIG_PTR(0x1013a000));
        ta_cols = 0;
        return;
    }
    ta_cols = I(uint16_t, 0xc2fd);
    ta_cells = I(uint32_t, 0xc2f1);
    uint32_t small = ta_cells / ta_cols, big = ta_cols;
    if (ta_cells / ta_cols > ta_cols) {
        small = ta_cols;
        big = ta_cells / ta_cols;
    }
    uint32_t c = big / 3;
    if (c <= 5)
        c = 5;
    if (c >= small)
        c = small;
    ta_corridor = c;
    ta_min = (int32_t)(ta_corridor * 0x50) / 100;
    if (ta_min <= 4)
        ta_min = 4;
    ta_area = (int32_t)(ta_corridor * 0x700) / 10;
    ta_aoas = list_new();
    ta_kts = list_new();
    ta_clear_table();
    ta_given = 0;
    ta_near = (ta_cols >> 4) > 1 ? (int32_t)(ta_cols >> 4) : 1;
    if (!ta_aoas || !ta_kts)
        DebugStr((const char *)ORIG_PTR(0x1013a03c));
}

/* 0x10049744: a new, empty AOA */
int32_t *__cdecl aoa_new(void)
{
    int32_t *a = NULL;
    if (ta_aoas)
        a = list_add(ta_aoas, 1, 0x24, NULL, 0);
    if (!a)
        return NULL;
    a[4] = 0;
    a[3] = 0;
    a[1] = 0;
    a[2] = 0;
    a[5] = 0;
    a[6] = 0;
    a[7] = 1;
    a[8] = 1;
    a[0] = (int32_t)(uintptr_t)list_new();
    if (!a[0])
        return NULL;
    return a;
}

/* 0x10049ee4: a sector added to an AOA's list (sector, row, column) */
uint32_t *__cdecl aoa_add_sector(int32_t *aoa, uint32_t sector)
{
    uint32_t *e = list_add((void *)(uintptr_t)aoa[0], 1, 0xc, NULL, 0);
    e[0] = sector;
    e[1] = SECTOR_ROW(sector);
    e[2] = SECTOR_COL(sector);
    aoa[3] = *(int32_t *)(uintptr_t)aoa[0];
    aoa[2] = (int32_t)sector;
    return e;
}

/* 0x1004a2e7: a key terrain of the type within ta_near sectors of `sector` */
int32_t *__cdecl kt_find(uint32_t sector, int32_t type)
{
    if (!ta_kts)
        return NULL;
    int32_t *k = list_first(ta_kts);
    int32_t row = (int32_t)SECTOR_ROW(sector), col = (int32_t)SECTOR_COL(sector);
    for (; k; k = list_next(ta_kts, k)) {
        if (k[0] != type)
            continue;
        int32_t dr = row - (int32_t)SECTOR_ROW(k[1]), dc = col - (int32_t)SECTOR_COL(k[1]);
        if ((dr < 0 ? -dr : dr) <= ta_near && (dc < 0 ? -dc : dc) <= ta_near)
            return k;
    }
    return NULL;
}

/* 0x1004a229: a key terrain, unless one of the type is already near */
int32_t *__cdecl kt_add(int32_t type, uint32_t sector, int32_t value)
{
    int32_t *k = kt_find(sector, type);
    if (k)
        return k;
    if (ta_kts)
        k = list_add(ta_kts, 1, 0xc, NULL, 0);
    if (!k)
        return NULL;
    k[0] = type;
    k[1] = (int32_t)sector;
    k[2] = value;
    DebugStr((const char *)ORIG_PTR(0x1013a224), type, sector, SECTOR_ROW(sector), SECTOR_COL(sector));
    return k;
}

/* 0x1004b03a: an AOA from a scenario record (its values at +10: four fields, the
 * sectors from the sixth on, up to 15, ending at 0) */
int32_t __cdecl sdl_aoa(uint8_t *rec)
{
    if (!ta_given && !ta_cols)
        ta_init();
    int32_t *a = aoa_new();
    if (!a)
        return 0;
    a[4] = P(int32_t, rec, 10);
    a[5] = P(int32_t, rec, 0xe);
    a[6] = P(int32_t, rec, 0x12);
    a[7] = P(int32_t, rec, 0x16);
    a[8] = P(int32_t, rec, 0x1a);
    a[1] = P(int32_t, rec, 0x1e);
    for (int i = 5; i < 0x14 && P(int32_t, rec, 10 + i * 4); i++)
        aoa_add_sector(a, P(uint32_t, rec, 10 + i * 4));
    ta_given++;
    return 1;
}

/* 0x1004b119: a key terrain from a scenario record (type, sector, value) */
int32_t __cdecl sdl_kt(uint8_t *rec)
{
    if (!ta_given && !ta_cols)
        ta_init();
    return kt_add(P(int32_t, rec, 0xe), P(uint32_t, rec, 10), P(int32_t, rec, 0x12)) != NULL;
}

#define SEEN ((uint8_t *)ORIG_PTR(0x1017bcf8)) /* the sectors looked at (0x800) */

/* the step to the next sector in direction `dir`: 0 along the row, 1 down to the right,
 * 2 down, 3 down to the left */
static uint32_t dir_step(uint32_t dir) { return dir == 0 ? 1 : dir == 1 ? ta_cols + 1 : dir == 2 ? ta_cols : ta_cols - 1; }

/* 0x10048cbe: where the run of open sectors from `sector` in direction `dir` ends
 * (`sector_run`), or a negative number */
int32_t __cdecl corridor_end(uint32_t sector, uint32_t dir) { return sector_run((int)(sector & 0xffff), dir); }

/* 0x10048cec: marks the sectors of the run from `from` to `to` as looked at, and returns
 * its length, or 0 when that is not more than the corridor length (ta_corridor along a row
 * or column, ta_min diagonally). A direction above 3 marks only `from` and returns 1. */
int32_t __cdecl corridor_length(uint32_t from, uint32_t to, uint32_t dir)
{
    int32_t n = 1;
    SEEN[from] = 1;
    if (dir > 3)
        return n;
    if (dir == 0) {
        for (uint32_t c = from; c <= to; c++)
            SEEN[c] = 1;
        n = (int32_t)(to - from);
    } else {
        for (uint32_t c = from; c <= to; c += dir_step(dir)) {
            SEEN[c] = 1;
            n++;
        }
    }
    int32_t least = (dir == 0 || dir == 2) ? (int32_t)ta_corridor : ta_min;
    return n <= least ? 0 : n;
}

/* 0x10049543: an AOA's number across its direction: the row (0), row minus column (1),
 * the column (2) or row plus column (3); 0 for another direction */
uint32_t __cdecl corridor_line(uint32_t sector, uint32_t dir)
{
    switch (dir) {
    case 0:
        return SECTOR_ROW(sector);
    case 1:
        return SECTOR_ROW(sector) - SECTOR_COL(sector);
    case 2:
        return SECTOR_COL(sector);
    case 3:
        return SECTOR_ROW(sector) + SECTOR_COL(sector);
    }
    return 0;
}

/* 0x10049805: a new AOA for the corridor from `from` to `to` in direction `dir` with all
 * its sectors (`n` is not read); it counts as found (ta_given) */
int32_t *__cdecl corridor_aoa(uint32_t from, uint32_t to, int32_t n, uint32_t dir)
{
    (void)n;
    int32_t *a = aoa_new();
    if (!a)
        return NULL;
    a[1] = (int32_t)from;
    a[2] = (int32_t)to;
    a[4] = (int32_t)dir;
    a[5] = (int32_t)corridor_line(from, dir);
    if (dir <= 3)
        for (uint32_t c = from; c <= to; c += dir_step(dir))
            aoa_add_sector(a, c);
    a[3] = *(int32_t *)(uintptr_t)a[0];
    ta_given++;
    return a;
}

/* 0x100485d6: in each of the four directions, every sector not looked at yet starts a run;
 * a run long enough becomes an AOA. The number of AOAs found so far (ta_given). */
int32_t __cdecl find_corridors(void)
{
    DebugStr((const char *)ORIG_PTR(0x1013a084));
    for (int32_t dir = 0; dir < 4; dir++) {
        ta_clear_table();
        for (uint32_t c = 0; c < ta_cells; c++) {
            if (SEEN[c])
                continue;
            SEEN[c] = 1;
            int32_t end = corridor_end(c, (uint32_t)dir);
            if (end < 0)
                continue;
            int32_t n = corridor_length(c, (uint32_t)end, (uint32_t)dir);
            if (n)
                corridor_aoa(c, (uint32_t)end, n, (uint32_t)dir);
        }
    }
    return ta_given;
}

/* 0x10048f5a: whether AOAs `a` and `b` (same direction) lie side by side: their lines
 * across the direction (corridor_line of their ends) come within ta_near, and one's end
 * lies within the other along the direction (columns for 0 and 1, rows for 2 and 3) */
int32_t __cdecl aoas_touch(const int32_t *a, const int32_t *b)
{
    if (b[4] != a[4])
        return 0;
    uint32_t ar1 = SECTOR_ROW(a[1]), ar2 = SECTOR_ROW(a[2]), br1 = SECTOR_ROW(b[1]), br2 = SECTOR_ROW(b[2]);
    uint32_t ac1 = SECTOR_COL(a[1]), ac2 = SECTOR_COL(a[2]), bc1 = SECTOR_COL(b[1]), bc2 = SECTOR_COL(b[2]);
    uint32_t la1 = corridor_line((uint32_t)a[1], (uint32_t)a[4]), la2 = corridor_line((uint32_t)a[2], (uint32_t)a[4]);
    uint32_t lb1 = corridor_line((uint32_t)b[1], (uint32_t)b[4]), lb2 = corridor_line((uint32_t)b[2], (uint32_t)b[4]);
    if (!(crt_abs((int32_t)(la1 - lb1)) <= ta_near || crt_abs((int32_t)(la1 - lb2)) <= ta_near ||
          crt_abs((int32_t)(la2 - lb1)) <= ta_near || crt_abs((int32_t)(la2 - lb2)) <= ta_near))
        return 0;
    switch (a[4]) {
    case 0:
    case 1:
        return (bc1 <= ac2 && ac2 <= bc2) || (ac1 <= bc2 && bc2 <= ac2);
    case 2:
    case 3:
        return (br1 <= ar2 && ar2 <= br2) || (ar1 <= br2 && br2 <= ar2);
    }
    return 0;
}

/* 0x100499b8: AOAs `a` and `b` become one: when one lies within the other along the
 * direction (by column for directions 0 and 1, by row for 2 and 3), the inner one goes;
 * else a new AOA takes the first one's sectors up to where the other starts, then the
 * other's sectors (side by side with the first's, then the rest of the other), and both
 * go. The AOA left, or NULL for another direction (the original returns a stack value). */
int32_t *__cdecl aoas_merge(int32_t *a, int32_t *b)
{
    int by_col = a[4] == 0 || a[4] == 1;
    if (a[4] < 0 || a[4] > 3)
        return NULL;
#define POS(s) (by_col ? (int32_t)SECTOR_COL(s) : (int32_t)SECTOR_ROW(s))
    int32_t a1 = POS(a[1]), a2 = POS(a[2]), b1 = POS(b[1]), b2 = POS(b[2]);
#undef POS
    if (!(a1 < b1 || b2 < a2)) {
        aoa_free((void **)a);
        return b;
    }
    if (!(b1 < a1 || a2 < b2)) {
        aoa_free((void **)b);
        return a;
    }
    if (b1 < a1) {
        int32_t *t = a;
        a = b;
        b = t;
    }
    int32_t *n = aoa_new();
    if (!n)
        return a;
    n[1] = a[1];
    n[2] = a[1];
    n[4] = a[4];
    n[5] = a[5];
    n[3] = 0;
    int k = by_col ? 2 : 1; /* the entries' column or row */
    void *la = (void *)(uintptr_t)a[0], *lb = (void *)(uintptr_t)b[0];
    uint32_t *ea = list_first(la), *eb = list_first(lb);
    for (; ea && ea[k] < eb[k]; ea = list_next(la, ea))
        aoa_add_sector(n, ea[0]);
    if (ea) {
        aoa_add_sector(n, ea[0]);
        for (; eb && ea && ea[k] == eb[k]; ea = list_next(la, ea)) {
            aoa_add_sector(n, eb[0]);
            eb = list_next(lb, eb);
        }
        for (; eb; eb = list_next(lb, eb))
            aoa_add_sector(n, eb[0]);
    }
    aoa_free((void **)a);
    aoa_free((void **)b);
    return n;
}

/* 0x10048e81: merges the first pair of AOAs that touch; 1 when one was merged (and with no
 * AOA list at all), 0 when none touch */
int32_t __cdecl merge_once(void)
{
    if (!ta_aoas)
        return 1;
    for (int32_t *a = list_first(ta_aoas); a; a = list_next(ta_aoas, a))
        for (int32_t *b = list_next(ta_aoas, a); b; b = list_next(ta_aoas, b))
            if (aoas_touch(a, b)) {
                aoas_merge(a, b);
                return 1;
            }
    return 0;
}

/* 0x100486cf: merges AOAs until none touch. 1 */
int32_t __cdecl merge_corridors(void)
{
    DebugStr((const char *)ORIG_PTR(0x1013a09c));
    while (merge_once())
        ;
    return 1;
}

/* 0x10049276: an AOA meeting another at `sector` is open no more at that end (+0x1c at
 * its start, +0x20 at its end) */
void __cdecl aoa_close_end(int32_t *a, int32_t sector)
{
    if (!a[0])
        return;
    if (a[1] == sector)
        a[7] = 0;
    if (a[2] == sector)
        a[8] = 0;
}

/* 0x10049495: the first sector of AOA `a` that AOA `b` also has, or -1 */
int32_t __cdecl aoas_cross(const int32_t *a, const int32_t *b)
{
    void *la = (void *)(uintptr_t)a[0], *lb = (void *)(uintptr_t)b[0];
    for (int32_t *ea = list_first(la); ea; ea = list_next(la, ea))
        for (int32_t *eb = list_first(lb); eb; eb = list_next(lb, eb))
            if (*eb == *ea)
                return *eb;
    return -1;
}

/* 0x10048703: every crossing of two AOAs becomes key terrain (type 0, value 100), both
 * count as crossed (+0x18) and are closed at that end. 1 */
int32_t __cdecl find_key_terrain(void)
{
    DebugStr((const char *)ORIG_PTR(0x1013a0b4));
    if (!ta_aoas)
        return 1;
    for (int32_t *a = list_first(ta_aoas); a; a = list_next(ta_aoas, a))
        for (int32_t *b = list_first(ta_aoas); b; b = list_next(ta_aoas, b)) {
            int32_t c;
            if (b == a || (c = aoas_cross(a, b)) < 0)
                continue;
            kt_add(0, (uint32_t)c, 100);
            a[6] = 1;
            b[6] = 1;
            aoa_close_end(a, c);
            aoa_close_end(b, c);
        }
    return 1;
}

/* 0x10049412: the middle sector entry of an AOA's list, or NULL */
uint32_t *__cdecl aoa_middle(const int32_t *a)
{
    void *l = (void *)(uintptr_t)a[0];
    if (!l)
        return NULL;
    int32_t n = *(int32_t *)l;
    uint32_t *e = list_first(l);
    for (int32_t i = 0; e && i < n / 2; i++)
        e = list_next(l, e);
    return e;
}

/* 0x10048816: the middle of every AOA that crosses no other is secondary terrain (type 1,
 * value 50). 0 without AOAs, else 1 */
int32_t __cdecl find_secondary_terrain(void)
{
    DebugStr((const char *)ORIG_PTR(0x1013a0cc));
    if (!ta_aoas)
        return 0;
    for (int32_t *a = list_first(ta_aoas); a; a = list_next(ta_aoas, a)) {
        uint32_t *m;
        if (!a[6] && (m = aoa_middle(a)))
            kt_add(1, *m, 0x32);
    }
    return 1;
}

/* 0x1004ba20: the length of the path between two sectors (`sector_path_length`) */
int32_t __cdecl sector_gap(uint32_t a, uint32_t b) { return sector_path_length((int)(a & 0xffff), (int)(b & 0xffff)); }

/* 0x10049610: the shortest path from `sector` to an open end (+0x1c start, +0x20 end) of
 * an AOA other than `a` (30000 when there is none, 0 without AOAs) */
int32_t __cdecl open_end_gap(const int32_t *a, uint32_t sector)
{
    if (!ta_aoas)
        return 0;
    int32_t best = 30000;
    for (int32_t *b = list_first(ta_aoas); b; b = list_next(ta_aoas, b)) {
        if (b == a)
            continue;
        int32_t d;
        if (b[7] && (d = sector_gap(sector, (uint32_t)b[1])) > 0 && d < best)
            best = d;
        if (b[8] && (d = sector_gap(sector, (uint32_t)b[2])) > 0 && d < best)
            best = d;
    }
    return best;
}

/* 0x1004b426: whether the map cell at map point (x, y) is taken (bits 0 or 1) */
int32_t __cdecl point_blocked(int32_t x, int32_t y)
{
    int a, b, tx = x;
    uint32_t ty = (uint32_t)y;
    int32_t c = IsoVTilePosC(g_iso, &tx, &ty, &a, &b);
    uint32_t v = I(uint32_t *, 0x1934)[c];
    return (v & 1) || (v >> 1 & 1);
}

/* 0x1004b181: how blocked sector `sector` is, 0-100: of 29 points around its middle (the
 * middle, the 8 directions of 0x10139e88 once and twice, and a 4 by 3 grid), the share
 * taken. 100 for a sector beyond the grid. (The original turns the sector's place into a
 * cell twice, the second time taking the cell numbers as a place; kept.) */
uint32_t __cdecl sector_blocked(uint32_t sector)
{
    const int16_t *dirs = (const int16_t *)ORIG_PTR(0x10139e88);
    uint32_t s = sector & 0xffff;
    if ((int32_t)s > I(int32_t, 0xc2f1))
        return 100;
    int x, sx, sy;
    uint32_t y;
    uint32_t n = 0;
    IsoGetSectorCoordinates(g_iso, (int)s, &x, (int *)&y);
    IsoVTilePosC(g_iso, &x, &y, &sx, &sy);
    x = sx;
    y = (uint32_t)sy;
    IsoVTilePosC(g_iso, &x, &y, &sx, &sy);
    int32_t cx = sx, cy = sy;
    n += point_blocked((int16_t)cx, (int16_t)cy) == 1;
    for (int k = 0; k < 8; k++)
        n += point_blocked((int16_t)(dirs[k * 2] + cx), (int16_t)(dirs[k * 2 + 1] + cy)) != 0;
    for (int k = 0; k < 8; k++)
        n += point_blocked((int16_t)(dirs[k * 2] * 2 + cx), (int16_t)(dirs[k * 2 + 1] * 2 + cy)) != 0;
    cx -= 0x60;
    cy -= 0x30;
    for (int k = 0; k < 8; k += 2)
        for (int j = 0; j < 3; j++)
            n += point_blocked((int16_t)(dirs[k * 2] * j + cx), (int16_t)(dirs[k * 2 + 1] * j + cy)) != 0;
    return (uint32_t)(int32_t)(int64_t)((long double)(int64_t)n / 29.0 * 100.0);
}

/* 0x1004b735: the first of the sector's 8 neighbours (its record's +6) that is at most
 * `most` blocked, or -1 */
int32_t __cdecl open_neighbour(uint32_t sector, uint32_t most)
{
    uint32_t s = sector & 0xffff;
    if ((int32_t)s > I(int32_t, 0xc2f1))
        return -1;
    uint8_t *r = I(uint8_t *, 0xc2eb) + s * 0x1e;
    if (!r)
        return -1;
    for (int k = 0; k < 8; k++)
        if (sector_blocked(P(uint16_t, r, 6 + k * 2)) <= most)
            return P(int16_t, r, 6 + k * 2);
    return -1;
}

/* 0x100488bc: a base location (key terrain type 2) at `sector` when it is at most 20%
 * blocked, else at its first neighbour that is; the value is 100 less how blocked the
 * sector itself is. 0 when neither will do */
int32_t __cdecl base_at(uint32_t sector)
{
    uint32_t b = sector_blocked(sector);
    if (b <= 0x14) {
        kt_add(2, sector & 0xffff, (int32_t)(100 - b));
        return 1;
    }
    int32_t n = open_neighbour(sector, 0x14);
    if (n < 0)
        return 0;
    kt_add(2, (uint32_t)n, (int32_t)(100 - b));
    return 1;
}

/* 0x10048951: at each open end of an AOA further than ta_area from every other AOA's open
 * end, a base location. The number found */
int32_t __cdecl find_bases(void)
{
    DebugStr((const char *)ORIG_PTR(0x1013a0ec));
    if (!ta_aoas)
        return 0;
    int32_t n = 0;
    for (int32_t *a = list_first(ta_aoas); a; a = list_next(ta_aoas, a)) {
        if (a[7] && ta_area < open_end_gap(a, (uint32_t)a[1]) && base_at((uint32_t)a[1]))
            n++;
        if (a[8] && ta_area < open_end_gap(a, (uint32_t)a[2]) && base_at((uint32_t)a[2]))
            n++;
    }
    return n;
}

/* 0x10048a71: when fewer than four base locations came of it, another round: every open
 * AOA end tried as a base, and with still fewer than four, each key terrain before the
 * first base location that is an AOA's end, tried again for every AOA it ends */
void __cdecl find_alternate_bases(void)
{
    DebugStr((const char *)ORIG_PTR(0x1013a108));
    if (!ta_kts)
        return;
    uint32_t n = 0;
    int32_t *k = list_first(ta_kts);
    for (int32_t *a = list_first(ta_aoas); a; a = list_next(ta_aoas, a)) {
        if (a[7] && base_at((uint32_t)a[1]))
            n++;
        if (a[8] && base_at((uint32_t)a[2]))
            n++;
    }
    if (n >= 4)
        return;
    DebugStr((const char *)ORIG_PTR(0x1013a130));
    for (; k && k[0] != 2; k = list_next(ta_kts, k))
        for (int32_t *a = list_first(ta_aoas); a; a = list_next(ta_aoas, a))
            if (k[1] == a[1] || k[1] == a[2])
                base_at((uint32_t)k[1]);
}

/* 0x10049fa7: the debug log of an AOA and its sectors */
void __cdecl aoa_log_sectors(const int32_t *a)
{
    if (!a)
        return;
    DebugStr((const char *)ORIG_PTR(0x1013a158));
    DebugStr((const char *)ORIG_PTR(0x1013a160), a[4], a[3], a[5], a[1], a[2]);
    void *l = (void *)(uintptr_t)a[0];
    for (int32_t *e = list_first(l); e; e = list_next(l, e))
        DebugStr((const char *)ORIG_PTR(0x1013a194), e[0], e[1], e[2]);
}

/* 0x1004a05c: the debug log line of an AOA */
void __cdecl aoa_log(const int32_t *a)
{
    if (!a)
        return;
    DebugStr((const char *)ORIG_PTR(0x1013a1a4), a[4], SECTOR_ROW(a[1]), SECTOR_COL(a[1]), SECTOR_ROW(a[2]), SECTOR_COL(a[2]), a[3],
             *(int32_t *)(uintptr_t)a[0], a[6], a[7], a[8]);
}

/* 0x1004a109: every AOA to the debug log, with its sectors when `sectors` */
void __cdecl aoas_log(int32_t sectors)
{
    if (!ta_aoas)
        return;
    for (int32_t *a = list_first(ta_aoas); a; a = list_next(ta_aoas, a)) {
        if (!sectors)
            aoa_log(a);
        else
            aoa_log_sectors(a);
    }
}

/* 0x1004a18a: every key terrain to the debug log */
void __cdecl kts_log(void)
{
    if (!ta_kts)
        return;
    for (int32_t *k = list_first(ta_kts); k; k = list_next(ta_kts, k))
        DebugStr((const char *)ORIG_PTR(0x1013a1f8), k[0], SECTOR_ROW(k[1]), SECTOR_COL(k[1]), k[2]);
}

/* 0x10048270: the terrain analysis. Without AOAs from the scenario (ta_given) it looks for
 * corridors, halving the corridor length (and with it ta_min, at least 4, and ta_area)
 * until it finds some or the length is 1; then it merges them, finds key terrain,
 * secondary terrain and base locations (another round below four) and logs the result.
 * Without a sector grid it stops at once. */
void __stdcall ta_run(uint8_t *iso)
{
    g_iso = iso;
    DebugStr((const char *)ORIG_PTR(0x10139ea8));
    DebugStr((const char *)ORIG_PTR(0x10139ed0), I(uint16_t, 0xc2fd));
    ta_init();
    if (!ta_cols) {
        DebugStr((const char *)ORIG_PTR(0x10139ef4));
        return;
    }
    while (!ta_given && ta_corridor > 1) {
        DebugStr((const char *)ORIG_PTR(0x10139f10));
        DebugStr((const char *)ORIG_PTR(0x10139f2c), ta_cells / ta_cols, ta_cols, ta_corridor, ta_min, ta_near, ta_area);
        if (!find_corridors()) {
            ta_corridor /= 2;
            ta_min = (int32_t)(ta_corridor * 0x50) / 100;
            if (ta_min < 5)
                ta_min = 4;
            ta_area = (int32_t)(ta_corridor * 0x700) / 10;
        } else {
            merge_corridors();
            find_key_terrain();
            find_secondary_terrain();
            if ((uint32_t)find_bases() < 4)
                find_alternate_bases();
            DebugStr((const char *)ORIG_PTR(0x10139f84));
            aoas_log(0);
            DebugStr((const char *)ORIG_PTR(0x10139f94));
            kts_log();
        }
        DebugStr((const char *)ORIG_PTR(0x10139fb0), *(int32_t *)ta_aoas);
    }
    ta_done = 1;
    DebugStr((const char *)ORIG_PTR(0x10139fe8));
}

/* 0x1004a3e1: the sector of the key terrain of `type` (3 counts as 0) nearest to sector
 * `from` (by `sector_distance` from its place, ties to the later one), among those
 * `test` (from, sector) accepts when given; -1 without one */
int32_t __stdcall kt_nearest(uint32_t from, int32_t type, int32_t(__cdecl *test)(uint32_t, int32_t))
{
    if (!ta_kts) {
        DebugStr((const char *)ORIG_PTR(0x1013a248));
        return -1;
    }
    if (type == 3)
        type = 0;
    int32_t *best = NULL, least = 10000;
    for (int32_t *k = list_first(ta_kts); k; k = list_next(ta_kts, k)) {
        if (k[0] != type || (test && !test(from, k[1])))
            continue;
        int x, y;
        IsoGetSectorCoordinates(g_iso, k[1], &x, &y);
        int32_t d = sector_distance(x, y, from);
        if (d > 0 && d <= least) {
            best = k;
            least = d;
        }
    }
    return best ? best[1] : -1;
}

/* 0x1004abf2: the debug log of every sector with units in it: its place, the units and how
 * the local player stands there (`sector_balance`) */
void __cdecl sector_threats_log(void)
{
    uint8_t me = I(uint8_t, 0x1b65);
    for (uint32_t c = 0; c < ta_cells; c++) {
        int16_t n = P(int16_t, I(uint8_t *, 0xc2eb), c * 0x1e);
        if (n)
            DebugStr((const char *)ORIG_PTR(0x1013a37c), c, SECTOR_ROW(c), SECTOR_COL(c), n,
                     sector_balance((int32_t)c, me));
    }
}

/* 0x1004acb9 (exported) */
void __stdcall IsoPrintSectorThreatsC(uint8_t *iso)
{
    g_iso = iso;
    sector_threats_log();
}

/* 0x1004acd8 (exported): the type of the key terrain at sector `sector`, or -1 */
int32_t __stdcall IsoGetTerrainTypeC(uint8_t *iso, int32_t sector)
{
    g_iso = iso;
    if (!ta_kts) {
        DebugStr((const char *)ORIG_PTR(0x1013a3b0));
        return -1;
    }
    for (int32_t *k = list_first(ta_kts); k; k = list_next(ta_kts, k))
        if (k[1] == sector)
            return k[0];
    return -1;
}

static void put_line(HMMIO f, const char *line) { mmioWrite(f, line, (LONG)g_strlen(line)); }

/* 0x1004ad6c: runs the analysis and writes its results into the scenario description
 * being saved: each AOA (direction, line, crossed, open ends) with its sectors, then the
 * key terrains (sector, type, value). 1 */
int32_t __cdecl ta_write(HMMIO f)
{
    char line[256];
    DebugStr((const char *)ORIG_PTR(0x1013a404), I(uint16_t, 0xc2fd));
    ta_run(g_iso);
    wsprintfA(line, (const char *)ORIG_PTR(0x1013a424));
    put_line(f, line);
    for (int32_t *a = list_first(ta_aoas); a; a = list_next(ta_aoas, a)) {
        wsprintfA(line, (const char *)ORIG_PTR(0x1013a474), a[4], a[5], a[6], a[7], a[8]);
        put_line(f, line);
        void *l = (void *)(uintptr_t)a[0];
        for (int32_t *e = list_first(l); e; e = list_next(l, e)) {
            wsprintfA(line, (const char *)ORIG_PTR(0x1013a490), e[0]);
            put_line(f, line);
        }
        wsprintfA(line, (const char *)ORIG_PTR(0x1013a498));
        put_line(f, line);
    }
    wsprintfA(line, (const char *)ORIG_PTR(0x1013a49c));
    put_line(f, line);
    for (int32_t *k = list_first(ta_kts); k; k = list_next(ta_kts, k)) {
        wsprintfA(line, (const char *)ORIG_PTR(0x1013a4c8), k[1], k[0], k[2]);
        put_line(f, line);
    }
    wsprintfA(line, (const char *)ORIG_PTR(0x1013a4e4));
    put_line(f, line);
    return 1;
}
