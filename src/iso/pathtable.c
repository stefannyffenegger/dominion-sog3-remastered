/* The game logic, 0x100983ee-0x1009a526: the path table (0xe113: 0x20 bytes; +0 where the
 * search for a free sector record starts, +4 the number of sector records, +8 the records,
 * +0xc the number of areas, +0x10 the areas, +0x14 the number of cells, +0x18 the rows,
 * +0x1a the columns, +0x1c a byte per cell: below 0x80 an area, 0x80-0xfd a sector, 0xfe
 * open, 0xff blocked), the sector under a point, whether a point is on the map, and adding
 * and linking sectors. A sector record (0x46c bytes): +0 in use, +4 its box (x1, y1, x2,
 * y2), +0xc a copy, +0x14 its centre, +0x18 the number of links, +0x1a 20 links (sector, or
 * -1, and distance), +0x6a the number of edges, +0x6c 128 edges (cell, then x and y). */
#include "iso_core.h"
#include "vecscore.h"
#include "aim.h"
#include "aibuild.h"
#include "pathfind.h"
#include "msgbox.h"
#include "pathtable.h"

#define TABLE I(uint8_t *, 0xe113)
#define message_box ORIG(void(__cdecl *)(int, const char *, const char *, int), 0x1005c515)
#define crt_abs ORIG(int(__cdecl *)(int), 0x100f4f80)
#define crt_sqrt ORIG(long double(__cdecl *)(double), 0x100f4dd0)
#define SECTOR_SIZE 0x46c

/* 0x100983ee: the open (0xfe) and blocked (0xff) cells: blocked cells (bit 0) count as
 * open again when what stands there is a transport (kind 0x88-0x9f) */
void __cdecl path_table_fill(uint8_t *cells)
{
    uint8_t *t = TABLE;
    for (int32_t r = 0; r < P(int16_t, t, 0x18); r++)
        for (int32_t c = 0; c < P(int16_t, t, 0x1a); c++) {
            int32_t k = P(int16_t, t, 0x1a) * r + c;
            uint32_t m = I(uint32_t *, 0x1934)[k];
            if (!(m & 1)) {
                cells[k] = 0xfe;
                continue;
            }
            cells[k] = 0xff;
            uint32_t id = m >> 16 & 0xfff;
            if (id) {
                uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
                cells[k] = (!u || P(int32_t, u, 0x10) < 0x88 || P(int32_t, u, 0x10) > 0x9f) ? 0xfe : 0xff;
            }
        }
}

/* 0x10098542: (re)makes the path table at the map's size and fills it; in the map editor
 * also the editor's path buffer. Nonzero if all went well */
int32_t __cdecl path_table_init(void)
{
    int ok;
    if (TABLE)
        path_table_free();
    TABLE = winmalloc(0x20, 0);
    if (!TABLE) {
        ok = 0;
    } else {
        uint32_t *t = (uint32_t *)TABLE;
        t[0] = t[1] = t[2] = t[3] = t[4] = 0;
        P(int16_t, t, 0x18) = (int16_t)I(int32_t, ISO_MAP_H);
        P(int16_t, t, 0x1a) = (int16_t)I(int32_t, ISO_MAP_W);
        t[5] = (uint32_t)(P(int16_t, t, 0x18) * P(int16_t, t, 0x1a));
        t[7] = (uint32_t)(uintptr_t)winmalloc(t[5], 0);
        ok = t[7] != 0;
        if (ok)
            path_table_fill(P(uint8_t *, TABLE, 0x1c));
        else
            OutputDebugStringA((const char *)ORIG_PTR(0x10153268));
    }
    if (!I(int32_t, ISO_HAVE_SPRITES) && !path_buffer_alloc())
        ok = 0;
    if (!ok)
        OutputDebugStringA((const char *)ORIG_PTR(0x1015329c));
    return ok;
}

/* 0x10098865: whether a point (screen-relative) lies inside the map */
int32_t __cdecl point_on_map(int32_t x, int32_t y)
{
    int32_t mx = x + I(int32_t, 0xd709), my = y + I(int32_t, 0xd71e);
    return !(mx < 1 || I(int32_t, 0xd6f1) <= mx || my < 1 || I(int32_t, 0xd6f5) <= my);
}

/* 0x100987c8: the path table's value for the cell under a point, or 0xff */
uint32_t __cdecl path_cell_at(int32_t x, uint32_t y)
{
    if (point_on_map(x, (int32_t)y) == 1) {
        int tx = x, ty = (int)y, a, b;
        int32_t c = IsoVTilePos(g_iso, &tx, &ty, &a, &b);
        if (c >= 0 && c < P(int32_t, TABLE, 0x14))
            return P(uint8_t *, TABLE, 0x1c)[c];
    }
    return 0xff;
}

/* 0x100988d9: area n (0x2a bytes: a count, then 20 sector numbers, -1 when free) */
uint8_t *__cdecl path_area(int32_t n) { return P(uint8_t *, TABLE, 0x10) + n * 0x2a; }

/* 0x10098905: sector n (0x46c bytes, see above) */
uint8_t *__cdecl path_sector(int32_t n) { return P(uint8_t *, TABLE, 8) + n * SECTOR_SIZE; }

/* 0x10098952: the number of sector records */
int32_t __cdecl path_sector_count(void) { return P(int32_t, TABLE, 4); }

/* 0x10098970: walks a path's 20 sector slots without effect (a leftover) */
void __cdecl path_slots_walk(void *path) { (void)path; }

static int32_t ftol(long double v) { return (int32_t)(int64_t)v; }

/* the sector line's probe at a point: 1 off the table, 0 on a cell that is neither open nor
 * a sector (cells taken by a unit count even if open), -1 to go on */
static int32_t line_probe(int32_t x, int32_t y)
{
    int tx = x, ty = y, a, b;
    int32_t c = IsoVTilePos(g_iso, &tx, &ty, &a, &b);
    if (c < 0 || P(int32_t, TABLE, 0x14) <= c)
        return 1;
    uint32_t m = I(uint32_t *, 0x1934)[c];
    if (!(m & 1) || (m >> 16 & 0xfff)) {
        uint32_t v = P(uint8_t *, TABLE, 0x1c)[c];
        if (v < 0x80 || v >= 0xfe)
            return 0;
    }
    return -1;
}

/* 0x100989da: walks a sector's line from its first point to its second in steps of 4, with
 * probes 6 to each side; 0 if a probe meets a cell that is not a sector, else 1. The float
 * math follows the original's x87 code */
int32_t __cdecl sector_corridor_clear(uint8_t *s)
{
    float a[2] = {(float)P(int16_t, s, 4), (float)P(int16_t, s, 6)};
    float b[2] = {(float)P(int16_t, s, 8), (float)P(int16_t, s, 10)};
    float dir[2], l[2], r[2];
    vec_direction(a, b, dir);
    l[0] = dir[0], l[1] = dir[1];
    vec_rotate(l, 90.0f);
    r[0] = dir[0], r[1] = dir[1];
    vec_rotate(r, 270.0f);
    long double dy = (long double)a[1] - b[1], dx = (long double)a[0] - b[0];
    float dist = (float)crt_sqrt((double)(dy * dy + dx * dx));
    float done = 0.0f, px = a[0], py = a[1];
    while (done < dist) {
        int32_t v = line_probe(ftol(px), ftol(py));
        if (v < 0)
            v = line_probe(ftol((long double)l[0] * 6.0L + px), ftol((long double)l[1] * 6.0L + py));
        if (v < 0)
            v = line_probe(ftol((long double)r[0] * 6.0L + px), ftol((long double)r[1] * 6.0L + py));
        if (v >= 0)
            return v;
        px = (float)((long double)dir[0] * 4.0L + px);
        long double ny = (long double)dir[1] * 4.0L + py; /* used unrounded once */
        py = (float)ny;
        long double ey = ((long double)a[1] - ny) * ((long double)a[1] - py);
        long double ex = ((long double)a[0] - px) * ((long double)a[0] - px);
        done = (float)crt_sqrt((double)(ey + ex));
    }
    return 1;
}

/* 0x10098dd4: checks a loaded sector: a line sector (more than one edge) whose line is not
 * clear brings up "This map needs to be resaved". (It also looks up the cells under both
 * corners of its box and tests them, without using the result.) */
void __cdecl sector_check(uint8_t *s)
{
    int x = P(int16_t, s, 0xc), y = P(int16_t, s, 0xe), a, b;
    IsoVTilePos(g_iso, &x, &y, &a, &b);
    x = P(int16_t, s, 0x10), y = P(int16_t, s, 0x12);
    IsoVTilePos(g_iso, &x, &y, &a, &b);
    if (P(int16_t, s, 0x6a) > 1 && !sector_corridor_clear(s))
        message_box(0, (const char *)ORIG_PTR(0x101532c4), (const char *)ORIG_PTR(0x101532bc), 0);
}

static int16_t link_dist(int32_t dx, int32_t dy) { return (int16_t)ftol(crt_sqrt((double)(dy * dy + dx * dx))); }

/* a free slot in an area for sector n */
static void area_join(uint8_t *area, int32_t n)
{
    for (int32_t i = 0; i < 0x14; i++)
        if (P(int16_t, area, 2 + i * 2) < 0) {
            P(int16_t, area, 2 + i * 2) = (int16_t)n;
            P(int16_t, area, 0)++;
            return;
        }
}

/* links sector `to` (record t) into the first free slot of sector s; the distance between
 * the centres is the same either way round */
static void sector_join(uint8_t *s, int32_t to, uint8_t *t)
{
    for (int32_t i = 0; i < 0x14; i++)
        if (P(int16_t, s, 0x1a + i * 4) < 0) {
            P(int16_t, s, 0x1a + i * 4) = (int16_t)to;
            P(int16_t, s, 0x1c + i * 4) =
                link_dist(P(int16_t, s, 0x14) - P(int16_t, t, 0x14), P(int16_t, s, 0x16) - P(int16_t, t, 0x16));
            P(int16_t, s, 0x18)++;
            return;
        }
}

/* 0x1009904c: adds a sector with the box (x1,y1)-(x2,y2) in the first free record (from
 * table +0, else growing the table) and returns its number. Its centre is the middle of the
 * box snapped to its tile. Placed in an area (cell below 0x80) it links to the area's
 * sectors (distances from (x1,y1)) and joins the area; placed on a sector it takes that
 * sector's links and joins the first two areas holding it. Either way its links then link
 * back to it */
int32_t __cdecl sector_add(int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    uint8_t *s = NULL;
    int32_t n = 0;
    for (int32_t pass = 0; pass < 2 && !s; pass++) {
        int32_t k = P(int32_t, TABLE, 0);
        if (pass) {
            k = P(int32_t, TABLE, 4);
            sector_table_grow();
        }
        for (; k < P(int32_t, TABLE, 4); k++) {
            uint8_t *c = path_sector(k);
            if (P(int32_t, c, 0))
                continue;
            n = k, s = c;
            P(int16_t, s, 0x18) = 0;
            for (int32_t i = 0; i < 0x14; i++)
                P(int16_t, s, 0x1a + i * 4) = P(int16_t, s, 0x1c + i * 4) = -1;
            P(int16_t, s, 0x6a) = 0;
            break;
        }
    }
    P(int32_t, s, 0) = 1;
    P(int16_t, s, 4) = P(int16_t, s, 0xc) = (int16_t)x1;
    P(int16_t, s, 6) = P(int16_t, s, 0xe) = (int16_t)y1;
    P(int16_t, s, 8) = P(int16_t, s, 0x10) = (int16_t)x2;
    P(int16_t, s, 10) = P(int16_t, s, 0x12) = (int16_t)y2;
    P(int16_t, s, 0x14) = (int16_t)(((int16_t)x2 + (int16_t)x1) / 2);
    P(int16_t, s, 0x16) = (int16_t)(((int16_t)y2 + (int16_t)y1) / 2);
    int tx = P(int16_t, s, 0x14), ty = P(int16_t, s, 0x16), sx, sy;
    IsoVTilePos(g_iso, &tx, &ty, &sx, &sy);
    P(int16_t, s, 0x14) = (int16_t)(sx + 0x20);
    P(int16_t, s, 0x16) = (int16_t)(sy + 0x10);
    uint32_t cell = path_cell_at(P(int16_t, s, 0x14), (uint32_t)(int32_t)P(int16_t, s, 0x16));
    if (cell == 0xff)
        cell = (uint32_t)sector_cell_near(P(int16_t, s, 0x14), P(int16_t, s, 0x16));
    if ((int32_t)cell < 0x80) {
        uint8_t *area = path_area((int32_t)cell);
        path_slots_walk(area);
        int32_t k = 0;
        for (int32_t i = 0; i < 0x14; i++) {
            int16_t o = P(int16_t, area, 2 + i * 2);
            if (o < 0)
                continue;
            P(int16_t, s, 0x1a + k * 4) = o;
            uint8_t *os = path_sector(P(int16_t, s, 0x1a + k * 4));
            P(int16_t, s, 0x1c + k * 4) =
                link_dist((int16_t)x1 - P(int16_t, os, 0x14), (int16_t)y1 - P(int16_t, os, 0x16));
            k++;
        }
        P(int16_t, s, 0x18) = P(int16_t, area, 0);
        area_join(area, n);
        path_slots_walk(area);
    } else if ((int32_t)cell < 0xfe) {
        int32_t on = (int32_t)cell - 0x80;
        uint8_t *os = path_sector(on);
        int32_t k = 0;
        for (int32_t i = 0; i < 0x14; i++)
            if (P(int16_t, os, 0x1a + i * 4) >= 0) {
                P(int16_t, s, 0x1a + k * 4) = P(int16_t, os, 0x1a + i * 4);
                P(int16_t, s, 0x1c + k * 4) = P(int16_t, os, 0x1c + i * 4);
                k++;
            }
        P(int16_t, s, 0x18) = P(int16_t, os, 0x18);
        uint8_t *a1 = NULL, *a2 = NULL;
        for (int32_t j = 0; j < P(int32_t, TABLE, 0xc); j++) {
            uint8_t *area = path_area(j);
            for (int32_t i = 0; i < 0x14; i++) {
                if (P(int16_t, area, 2 + i * 2) != on)
                    continue;
                if (!a1) {
                    a1 = area;
                } else if (!a2) {
                    a2 = area;
                    break;
                }
            }
            if (a2)
                break;
        }
        area_join(a1, n);
        area_join(a2, n);
        path_slots_walk(a1);
        path_slots_walk(a2);
    }
    for (int32_t i = 0; i < P(int16_t, s, 0x18); i++)
        sector_join(path_sector(P(int16_t, s, 0x1a + i * 4)), n, s);
    return n;
}

/* 0x10099cc3: links sectors a and b both ways */
void __cdecl sector_link(int32_t a, int32_t b)
{
    uint8_t *sa = path_sector(a), *sb = path_sector(b);
    sector_join(sa, b, sb);
    sector_join(sb, a, sa);
}

/* one end of a new line sector: its only edge is the cell under the point */
static int32_t line_end(int32_t x, int32_t y)
{
    int32_t n = sector_add(x, y, x, y);
    uint8_t *s = path_sector(n);
    int tx = (int16_t)x, ty = (int16_t)y, sx, sy;
    P(int32_t, s, 0x6c) = IsoVTilePos(g_iso, &tx, &ty, &sx, &sy);
    P(int16_t, s, 0x70) = (int16_t)(sx + 0x20);
    P(int16_t, s, 0x72) = (int16_t)(sy + 0x10);
    P(int16_t, s, 0x6a) = 1;
    return n;
}

/* 0x10099e8a: adds a pair of linked one-point sectors at (x1,y1) and (x2,y2), if there is
 * a path table */
void __cdecl sector_add_pair(int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    if (!TABLE)
        return;
    int32_t a = line_end(x1, y1);
    int32_t b = line_end(x2, y2);
    sector_link(a, b);
}

/* 0x1009a456: the index of the sector's edge on the given cell, or -1 */
int32_t __cdecl sector_edge_find(int32_t cell, uint8_t *s)
{
    for (int32_t i = 0; i < P(int16_t, s, 0x6a); i++)
        if (P(int32_t, s, 0x6c + i * 8) == cell)
            return i;
    return -1;
}

/* 0x1009a4ad: the index of the sector's edge whose cell number is nearest the given one
 * (the first of equals), or -1 */
int32_t __cdecl sector_edge_nearest(int32_t cell, uint8_t *s)
{
    int32_t best = 1000000, at = -1;
    for (int32_t i = 0; i < P(int16_t, s, 0x6a); i++) {
        int32_t d = crt_abs(P(int32_t, s, 0x6c + i * 8) - cell);
        if (d < best)
            best = d, at = i;
    }
    return at;
}

/* 0x1009a526: the debug overlay of the path sectors (iso+0xeeb bit 2): for each sector its
 * box's diagonal, lines from its centre to its linked sectors' centres, and its number */
void __cdecl path_sectors_draw(void)
{
    uint8_t *t = TABLE;
    if (!(I(uint8_t, 0xeeb) & 4) || !t)
        return;
    HDC dc = I(HDC, 0xd7b3);
    int16_t sx = (int16_t)I(int32_t, 0xcd82), sy = (int16_t)I(int32_t, 0xcd86);
    HGDIOBJ pen = GetStockObject(6), brush = GetStockObject(5);
    HGDIOBJ old_pen = SelectObject(dc, pen), old_brush = SelectObject(dc, brush);
    for (int32_t k = 0; k < P(int32_t, t, 4); k++) {
        uint8_t *s = P(uint8_t *, t, 8) + k * 0x46c;
        if (!P(int32_t, s, 0))
            continue;
        MoveToEx(dc, (int16_t)(P(int16_t, s, 4) - sx), (int16_t)(P(int16_t, s, 6) - sy), NULL);
        LineTo(dc, (int16_t)(P(int16_t, s, 8) - sx), (int16_t)(P(int16_t, s, 10) - sy));
        for (int l = 0; l < 0x14; l++) {
            int16_t o = P(int16_t, s, 0x1a + l * 4);
            if (o < 0)
                continue;
            uint8_t *os = P(uint8_t *, t, 8) + o * 0x46c;
            MoveToEx(dc, (int16_t)(P(int16_t, s, 0x14) - sx), (int16_t)(P(int16_t, s, 0x16) - sy), NULL);
            LineTo(dc, (int16_t)(P(int16_t, os, 0x14) - sx), (int16_t)(P(int16_t, os, 0x16) - sy));
        }
        char num[8];
        ORIG(int(__cdecl *)(char *, const char *, ...), 0x100f6f40)(num, (const char *)ORIG_PTR(0x101532f8), k);
        TextOutA(dc, (int16_t)(P(int16_t, s, 0x14) - sx), (int16_t)(P(int16_t, s, 0x16) - sy), num, lstrlenA(num));
    }
    SelectObject(dc, old_pen);
    SelectObject(dc, old_brush);
}

#define SpriteSetPaintHook_ ORIG(uint32_t(__stdcall *)(void *, uint32_t, uint32_t, uint32_t), 0x100f4a3c)
#define SpriteGetScrollableClipBox_ ORIG(void(__stdcall *)(void *, RECT *), 0x100f4a9c)

/* 0x100986ad, 0x100987a3: the 0x20000-byte path buffer (0x10152f6c) made or freed. Not
 * reached by a test. */
void *__cdecl path_buffer_alloc(void)
{
    G(void *, 0x10152f6c) = winmalloc(0x20000, 0);
    return G(void *, 0x10152f6c);
}
void __cdecl path_buffer_free(void)
{
    winfree(G(void *, 0x10152f6c));
    G(void *, 0x10152f6c) = 0;
}

/* 0x1009b81b (exported): the map editor's path editing ends (0x1017c9e8 cleared, the old
 * paint hook +0xd7db/+0xd7d7 back, the view redrawn); not with sprites on (+0x154). Not
 * reached by a test. */
void __cdecl EDITPATH_EndEditModeC(void)
{
    if (I(int32_t, 0x154))
        return;
    G(int32_t, 0x1017c9e8) = 0;
    SpriteSetPaintHook_(I(void *, ISO_HSL), I(uint32_t, 0xd7db), I(uint32_t, 0xd7d7), 0);
    RECT r;
    SpriteGetScrollableClipBox_(I(void *, ISO_HSL), &r);
    SpriteRefreshRect(I(void *, ISO_HSL), &r);
}

/* 0x100986d3: the path table (+0xe113) freed with its three tables (+8, +0x10, +0x1c);
 * without sprites the edit mode ends and the path buffer goes too. Not reached by a test. */
void __cdecl path_table_free(void)
{
    uint8_t *t = I(uint8_t *, 0xe113);
    if (!t)
        return;
    winfree(P(void *, t, 8));
    P(void *, t, 8) = 0;
    winfree(P(void *, t, 0x10));
    P(void *, t, 0x10) = 0;
    winfree(P(void *, t, 0x1c));
    P(void *, t, 0x1c) = 0;
    winfree(t);
    I(uint8_t *, 0xe113) = 0;
    if (!I(int32_t, 0x154)) {
        EDITPATH_EndEditModeC();
        path_buffer_free();
    }
}

/* 0x1009995c: the path table's link from (x1, y1) to (x2, y2) (an entry of 0x46c bytes at
 * +8, from +0 to +4 of the table, in use, its two ends at +4..+0xa) is removed: unused, out
 * of its cell's area (below 0x80: an area of +0x10's entries, 20 slots) or, for a sector
 * cell (0x80-0xfd), out of the first two sector lists holding it; and out of every linked
 * entry's 20 neighbours (+0x1a, count +0x18). The original goes on with a null entry when
 * there is none (kept out here). Not reached by a test. */
void __cdecl path_link_remove(int16_t x1, int16_t y1, int16_t x2, int16_t y2)
{
    uint8_t *e = NULL;
    int32_t k = 0;
    for (int32_t i = P(int32_t, TABLE, 0); i < P(int32_t, TABLE, 4); i++) {
        uint8_t *q = P(uint8_t *, TABLE, 8) + i * 0x46c;
        if (P(int32_t, q, 0) == 1 && P(int16_t, q, 4) == x1 && P(int16_t, q, 6) == y1 && P(int16_t, q, 8) == x2 && P(int16_t, q, 10) == y2) {
            k = i;
            e = q;
            break;
        }
    }
    if (!e)
        return;
    P(int32_t, e, 0) = 0;
    uint32_t c = path_cell_at(P(int16_t, e, 0x14), (uint32_t)(int32_t)P(int16_t, e, 0x16));
    if ((int32_t)c < 0x80) {
        int16_t *a = (int16_t *)path_area((int32_t)c);
        for (int i = 0; i < 0x14; i++)
            if (a[i + 1] == k) {
                a[i + 1] = -1;
                a[0]--;
                break;
            }
    } else if ((int32_t)c < 0xfe) {
        path_sector((int32_t)c - 0x80);
        int16_t *first = NULL, *second = NULL;
        for (int32_t i = 0; i < P(int32_t, TABLE, 0xc) && !second; i++) {
            int16_t *l = (int16_t *)(P(uint8_t *, TABLE, 0x10) + i * 0x2a);
            for (int j = 0; j < 0x14; j++)
                if (l[j + 1] == k) {
                    if (!first) {
                        l[j + 1] = -1;
                        l[0]--;
                        first = l;
                    } else if (!second) {
                        l[j + 1] = -1;
                        l[0]--;
                        second = l;
                        break;
                    }
                }
        }
    }
    for (int i = 0; i < 0x14; i++) {
        int32_t n = P(int16_t, e, i * 4 + 0x1a);
        if (n < 0 || n >= P(int32_t, TABLE, 4))
            continue;
        uint8_t *q = P(uint8_t *, TABLE, 8) + n * 0x46c;
        for (int j = 0; j < 0x14; j++)
            if (P(int16_t, q, 0x1a + j * 4) == k) {
                P(int16_t, q, 0x1a + j * 4) = -1;
                P(int16_t, q, 0x1c + j * 4) = -1;
                P(int16_t, q, 0x18)--;
            }
    }
}

/* 0x10099feb: with a path table, the links at both ends of a removed pair of posts go. Not
 * reached by a test. */
void __cdecl sector_remove_pair(int16_t x1, int16_t y1, int16_t x2, int16_t y2)
{
    if (!I(void *, 0xe113))
        return;
    path_link_remove(x1, y1, x1, y1);
    path_link_remove(x2, y2, x2, y2);
}

/* 0x1009a03d (exported): the map editor's region view steps on: the cells of region
 * 0x10152f70 lose their mark (bits 8-11), the next region (wrapping at the table's count
 * +0xc) gets mark 1. Not reached by a test. */
void __cdecl PATH_NextRegionC(uint8_t *iso)
{
    g_iso = iso;
    uint8_t *cells = P(uint8_t *, TABLE, 0x1c);
    int16_t rows = P(int16_t, TABLE, 0x18), cols = P(int16_t, TABLE, 0x1a);
    for (int32_t r = 0; r < rows; r++)
        for (int32_t c = 0; c < cols; c++) {
            int32_t i = cols * r + c;
            if ((uint32_t)cells[i] == G(uint32_t, 0x10152f70))
                I(uint32_t *, 0x1934)[i] &= 0xfffff0ff;
        }
    G(uint32_t, 0x10152f70)++;
    if (P(int32_t, TABLE, 0xc) <= (int32_t)G(uint32_t, 0x10152f70))
        G(uint32_t, 0x10152f70) = 0;
    for (int32_t r = 0; r < rows; r++)
        for (int32_t c = 0; c < cols; c++) {
            int32_t i = cols * r + c;
            if ((uint32_t)cells[i] == G(uint32_t, 0x10152f70))
                I(uint32_t *, 0x1934)[i] = (I(uint32_t *, 0x1934)[i] & 0xfffff1ff) | 0x100;
        }
}

/* 0x10098f27: the cell value (area or sector, below 0xfe) nearest to (x, y), looked for in
 * the search rings 1-11 around its cell, which takes it; 0xff without one. Not reached by
 * a test. */
uint32_t __cdecl sector_cell_near(int32_t x, uint32_t y)
{
    int tx = x, ty = (int)y, a, b;
    int32_t c = IsoVTilePos(g_iso, &tx, &ty, &a, &b);
    for (int32_t r = 1; r < 0xc; r++) {
        uint8_t *ring = ring_entry(r);
        for (int32_t i = 0; i < P(int32_t, ring, 4); i++) {
            int32_t n = P(int32_t, P(uint8_t *, ring, 8), i * 8) + c;
            if (n < 0 || n >= P(int32_t, TABLE, 0x14))
                continue;
            uint8_t v = P(uint8_t *, TABLE, 0x1c)[n];
            if (v < 0xfe) {
                P(uint8_t *, TABLE, 0x1c)[c] = v;
                return v;
            }
        }
    }
    return 0xff;
}

/* 0x1009984b: the path table's links grown by 20, the new ones unused with no neighbours.
 * Not reached by a test. */
void __cdecl sector_table_grow(void)
{
    int32_t i = P(int32_t, TABLE, 4);
    P(int32_t, TABLE, 4) += 0x14;
    P(void *, TABLE, 8) = winrealloc(P(void *, TABLE, 8), (SIZE_T)(P(int32_t, TABLE, 4) * 0x46c), 1);
    for (; i < P(int32_t, TABLE, 4); i++) {
        uint8_t *e = P(uint8_t *, TABLE, 8) + i * 0x46c;
        P(int32_t, e, 0) = 0;
        for (int j = 0; j < 0x14; j++) {
            P(int16_t, e, j * 4 + 0x1a) = -1;
            P(int16_t, e, j * 4 + 0x1c) = -1;
        }
    }
}

uint32_t __cdecl RtShowGDISurface(void *rt);
uint32_t __cdecl RtRestoreFromGDISurface(void *rt);
#define g_strcat ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c80)

/* 0x100966bc: an error box (over the GDI surface) with `msg`; the original also puts
 * "File: %s Line: %d" before a copy of it, which it never shows. */
int32_t __cdecl path_error(const char *file, int32_t line, const char *msg, const char *title, UINT flags)
{
    char where[128];
    RtShowGDISurface(I(void *, ISO_APP));
    wsprintfA(where, (const char *)ORIG_PTR(0x1015310c), file, line);
    g_strcat(where, msg);
    int32_t r = MessageBoxA(GetActiveWindow(), msg, title, flags);
    RtRestoreFromGDISurface(I(void *, ISO_APP));
    return r;
}

/* Marks one cell of a link's band for path_mark_link: free cells (or blocked ones with a
 * unit on them) get the link's sector value and +0x1934 bit 28 set to `on`; 0 off the map */
static int mark_cell(int32_t k, uint32_t on, long double fx, long double fy)
{
    int x = (int32_t)fx, y = (int32_t)fy, a, b;
    int32_t c = IsoVTilePos(g_iso, &x, &y, &a, &b);
    if (c < 0 || P(int32_t, TABLE, 0x14) <= c)
        return 0;
    uint32_t *f = I(uint32_t *, 0x1934) + c;
    if (!(*f & 1) || ((*f >> 16 & 0xfff) && (*f & 1))) {
        P(uint8_t *, TABLE, 0x1c)[c] = (uint8_t)(k + 0x80);
        *f = (*f & 0xefffffff) | (on & 1) << 28;
    }
    return 1;
}

/* 0x10096767: the cells along link `k` (from one end to the other, a band three wide:
 * 0x101131cc to either side, steps of 0x101131d0) marked (`on` 1) or unmarked (0) as its
 * sector; 0 when the table is missing ("Path table is not initialized") or the band leaves
 * the map. Not reached by a test. */
int32_t __cdecl path_mark_link(int32_t k, uint32_t on)
{
    uint8_t *t = TABLE;
    if (!P(void *, t, 8) || !P(void *, t, 0x1c)) {
        path_error((const char *)ORIG_PTR(0x10152fa8), 0x229, (const char *)ORIG_PTR(0x10152f7c), (const char *)ORIG_PTR(0x10152f74), 0);
        return 0;
    }
    uint8_t *e = P(uint8_t *, t, 8) + k * 0x46c;
    float a[2] = {(float)P(int16_t, e, 4), (float)P(int16_t, e, 6)};
    float b[2] = {(float)P(int16_t, e, 8), (float)P(int16_t, e, 10)};
    float dir[2], left[2], right[2];
    vec_direction(a, b, dir);
    left[0] = dir[0];
    left[1] = dir[1];
    vec_rotate(left, 90.0f);
    right[0] = dir[0];
    right[1] = dir[1];
    vec_rotate(right, 270.0f);
    volatile float len = (float)crt_sqrt((double)(((long double)a[1] - b[1]) * ((long double)a[1] - b[1]) +
                                                  ((long double)a[0] - b[0]) * ((long double)a[0] - b[0])));
    volatile float done = 0.0f, cx = a[0], cy = a[1];
    long double side = G(float, 0x101131cc), step = G(float, 0x101131d0);
    while (done < len) {
        if (!mark_cell(k, on, cx, cy))
            return 0;
        if (!mark_cell(k, on, left[0] * side + cx, left[1] * side + cy))
            return 0;
        if (!mark_cell(k, on, right[0] * side + cx, right[1] * side + cy))
            return 0;
        cx = (float)(dir[0] * step + cx);
        long double ny = dir[1] * step + cy;
        cy = (float)ny;
        done = (float)crt_sqrt((double)(((long double)a[1] - ny) * ((long double)a[1] - ny) +
                                        ((long double)a[0] - cx) * ((long double)a[0] - cx)));
    }
    return 1;
}

/* 0x10096749 and 0x10096b8f: link `k`'s cells marked, unmarked */
int32_t __cdecl path_mark_link_on(int32_t k) { return path_mark_link(k, 1); }
int32_t __cdecl path_mark_link_off(int32_t k) { return path_mark_link(k, 0); }

/* 0x10098369: every link's cells marked; 0 without a table ("Path table is not
 * initialized"). Not reached by a test. */
int32_t __cdecl path_mark_all(void)
{
    if (!TABLE) {
        path_error((const char *)ORIG_PTR(0x10153244), 0x2ba, (const char *)ORIG_PTR(0x10153218), (const char *)ORIG_PTR(0x10153210), 0);
        return 0;
    }
    for (int32_t i = 0; i < *(int32_t *)TABLE; i++)
        path_mark_link_on(i);
    return 1;
}

/* 0x100962f0: the path nodes from `n` on (0x12 bytes each at +0x1984, next at +0xe) that
 * are in use (+8 above 0) go back on the free list (+0x1ad9, count +0xd697). The next one is
 * read after the node is relinked, so the walk follows the free list from there, as in the
 * original. Not reached by a test. */
void __cdecl path_nodes_free(int16_t n)
{
    for (int32_t i = n; i > 0; i = P(int16_t, I(uint8_t *, 0x1984), i * 0x12 + 0xe)) {
        uint8_t *q = I(uint8_t *, 0x1984) + i * 0x12;
        if (P(int8_t, q, 8) > 0) {
            P(int16_t, q, 0xe) = (int16_t)I(int32_t, 0x1ad9);
            P(int8_t, q, 8) = 0;
            I(int32_t, 0x1ad9) = i;
            I(int32_t, 0xd697)++;
        }
    }
}

/* 0x10096bad: the length of the path nodes from `n` on, starting at the point `from` (x
 * in the low word, y in the high one): each step's distance rounded, the original's way
 * (cut to 16 bits, then rounded as a float). Not reached by a test. */
int16_t __cdecl path_nodes_length(uint32_t from, int16_t n)
{
    int16_t total = 0, x = (int16_t)from, y = (int16_t)(from >> 16);
    while (n > 0) {
        uint8_t *q = I(uint8_t *, 0x1984) + n * 0x12;
        int32_t dx = x - P(int16_t, q, 4), dy = y - P(int16_t, q, 6);
        int16_t d = (int16_t)(int32_t)crt_sqrt((double)(dx * dx + dy * dy));
        total = (int16_t)(total + (int16_t)aim_round((float)d));
        x = P(int16_t, q, 4);
        y = P(int16_t, q, 6);
        n = P(int16_t, q, 0xe);
    }
    return total;
}

/* 0x10096d0d: a way between the middle cells of links `a` and `b` (path_find_band), its
 * nodes moved to their cells' centres; the first node, or -1. Not reached by a test. */
int16_t __cdecl path_link_way(int16_t a, int16_t b)
{
    uint8_t *e = P(uint8_t *, TABLE, 8);
    uint8_t *ea = e + a * 0x46c, *eb = e + b * 0x46c;
    int16_t head;
    int32_t n = path_find_band(P(int16_t, ea, 0x14), (uint32_t)(int32_t)P(int16_t, ea, 0x16), P(int16_t, eb, 0x14),
                               (uint32_t)(int32_t)P(int16_t, eb, 0x16), &head);
    if (n < 1)
        return -1;
    for (int16_t k = head; k > 0; k = P(int16_t, I(uint8_t *, 0x1984), k * 0x12 + 0xe)) {
        uint8_t *q = I(uint8_t *, 0x1984) + k * 0x12;
        int x = P(int16_t, q, 4), y = P(int16_t, q, 6), sx, sy;
        IsoVTilePos(g_iso, &x, &y, &sx, &sy);
        P(int16_t, q, 4) = (int16_t)(sx + 0x20);
        P(int16_t, q, 6) = (int16_t)(sy + 0x10);
    }
    return head;
}

/* 0x10096e7d: link `b`'s neighbour slot (4 bytes: the link, the length) holding link `a`,
 * or none */
int16_t *__cdecl path_link_slot(int16_t a, int16_t b)
{
    int16_t *l = (int16_t *)(P(uint8_t *, TABLE, 8) + b * 0x46c + 0x1a);
    for (int i = 0; i < 0x14; i++)
        if (l[i * 2] == a)
            return l + i * 2;
    return NULL;
}

/* An error box for path_link_all: "Error while building path table" (at `line`) */
static int32_t build_error(uint32_t file, int32_t line, uint32_t msg, uint32_t title)
{
    path_error((const char *)ORIG_PTR(file), line, (const char *)ORIG_PTR(msg), (const char *)ORIG_PTR(title), 0);
    return 0;
}

/* 0x100963b6: with more than one link, each link's neighbours (in 0x1017def0, 4 bytes
 * each, then into its list +0x1a, count +0x18): the links a way reaches from its middle
 * cell (searched once per pair, its own and the other's band unmarked meanwhile; the way's
 * length is kept and its nodes freed), or that already list it. 0 on an error. Not reached
 * by a test. */
int32_t __cdecl path_link_all(void)
{
    int16_t *found = (int16_t *)ORIG_PTR(0x1017def0);
    if (*(int32_t *)TABLE <= 1)
        return 1;
    for (int32_t k = 0; k < *(int32_t *)TABLE; k++) {
        if (!path_mark_link_off(k))
            return build_error(0x10152ff8, 0x3b4, 0x10152fd4, 0x10152fcc);
        int32_t cnt = 0;
        for (int32_t j = 0; j < *(int32_t *)TABLE; j++) {
            if (j == k)
                continue;
            int16_t *slot = path_link_slot((int16_t)k, (int16_t)j);
            if (slot) {
                found[cnt * 2] = (int16_t)j;
                found[cnt * 2 + 1] = slot[1];
                cnt++;
            } else if (k < j) {
                if (!path_mark_link_off(j))
                    return build_error(0x10153048, 0x3e5, 0x10153024, 0x1015301c);
                int16_t n = path_link_way((int16_t)k, (int16_t)j);
                if (!path_mark_link_on(j))
                    return build_error(0x10153098, 0x3ed, 0x10153074, 0x1015306c);
                if (n > -1) {
                    int16_t len = path_nodes_length(P(uint32_t, P(uint8_t *, TABLE, 8), 0x14 + k * 0x46c), n);
                    found[cnt * 2] = (int16_t)j;
                    found[cnt * 2 + 1] = len;
                    cnt++;
                    path_nodes_free(n);
                }
            }
        }
        if (!path_mark_link_on(k))
            return build_error(0x101530e8, 0x415, 0x101530c4, 0x101530bc);
        if (cnt > 0) {
            uint8_t *e = P(uint8_t *, TABLE, 8) + k * 0x46c;
            P(int16_t, e, 0x18) = (int16_t)cnt;
            for (int32_t i = 0; i < cnt; i++) {
                P(int16_t, e, 0x1a + i * 4) = found[i * 2];
                P(int16_t, e, 0x1c + i * 4) = found[i * 2 + 1];
            }
        }
    }
    return 1;
}

/* 0x10097893, 0x100978ec, 0x1009792c: whether (x, y) is inside the path table's cells,
 * its value, setting it */
int32_t __cdecl region_cell_valid(int32_t x, int32_t y)
{
    int32_t i = P(int16_t, TABLE, 0x1a) * y + x;
    return i >= 0 && i < P(int32_t, TABLE, 0x14);
}
uint8_t __cdecl region_cell_get(int32_t x, int32_t y) { return P(uint8_t *, TABLE, 0x1c)[P(int16_t, TABLE, 0x1a) * y + x]; }
void __cdecl region_cell_set(int32_t x, int32_t y, uint8_t v) { P(uint8_t *, TABLE, 0x1c)[P(int16_t, TABLE, 0x1a) * y + x] = v; }

#define REGION(r) ((int16_t *)ORIG_PTR(0x1017c9f0 + (r) * 0x2a)) /* the count, then 20 links */

/* 0x10097970: a link's sector value (0x80-0xfd) next to region `r` noted in its list */
void __cdecl region_note_link(int32_t r, uint8_t v)
{
    if (v < 0x80 || v >= 0xfe)
        return;
    int16_t *l = REGION(r);
    for (int32_t i = 0; i < l[0]; i++)
        if (l[i + 1] == v - 0x80)
            return;
    l[l[0] + 1] = (int16_t)(v - 0x80);
    l[0]++;
}

/* 0x10097a5c, 0x10097a84: the fill's stack (two ints a cell) */
int32_t *__cdecl fill_push(int32_t *sp, int32_t x, int32_t y)
{
    sp[0] = x;
    sp[1] = y;
    return sp + 2;
}
int32_t *__cdecl fill_pop(int32_t *sp, int32_t *x, int32_t *y)
{
    *x = sp[-2];
    *y = sp[-1];
    return sp - 2;
}

/* One side of a run for region_fill: the cell above or below (dy) pushed once per stretch
 * of open cells (0xfe); a link next to it noted */
static int32_t *fill_side(int32_t *sp, int32_t x, int32_t y, int32_t r, int *open)
{
    if (region_cell_valid(x, y) != 1)
        return sp;
    uint8_t v = region_cell_get(x, y);
    if (v == 0xfe) {
        if (*open == 1) {
            sp = fill_push(sp, x, y);
            *open = 0;
        }
    } else {
        *open = 1;
        region_note_link(r, v);
    }
    return sp;
}

/* One cell of a run for region_fill: 0 at its end (a cell that is not open, its link
 * noted); else the cells two rows off pushed when open, and the cell made region `r` */
static int fill_cell(int32_t **sp, int32_t x, int32_t y, int32_t r, int *up, int *down)
{
    if (region_cell_valid(x, y) == 1) {
        uint8_t v = region_cell_get(x, y);
        if (v != 0xfe) {
            region_note_link(r, v);
            return 0;
        }
    } else {
        return 0; /* (the original goes on outside the table: see the note at region_fill) */
    }
    *sp = fill_side(*sp, x, y + 1, r, up);
    *sp = fill_side(*sp, x, y - 1, r, down);
    if (region_cell_valid(x, y - 2) == 1 && region_cell_get(x, y - 2) == 0xfe)
        *sp = fill_push(*sp, x, y - 2);
    if (region_cell_valid(x, y + 2) == 1 && region_cell_get(x, y + 2) == 0xfe)
        *sp = fill_push(*sp, x, y + 2);
    region_cell_set(x, y, (uint8_t)r);
    return 1;
}

/* The two cells diagonally past a run's end (the rows are staggered) pushed when open */
static int32_t *fill_corner(int32_t *sp, int32_t x, int32_t y)
{
    if (region_cell_valid(x, y + 1) == 1 && region_cell_get(x, y + 1) == 0xfe)
        sp = fill_push(sp, x, y + 1);
    if (region_cell_valid(x, y - 1) == 1 && region_cell_get(x, y - 1) == 0xfe)
        sp = fill_push(sp, x, y - 1);
    return sp;
}

/* 0x100971da: the open cells (0xfe) reachable from (x, y) become region `r` (a scanline
 * fill on the staggered rows, its stack at 0x10152f6c), the links next to it noted; the
 * cell count. The original carries on through cells outside the table (writing there);
 * here such a cell ends the run. Not reached by a test. */
int32_t __cdecl region_fill(int32_t x, int32_t y, int32_t r)
{
    int32_t *base = G(int32_t *, 0x10152f6c), *sp = fill_push(base, x, y);
    int32_t n = 0;
    while (sp > base) {
        int32_t px, py;
        sp = fill_pop(sp, &px, &py);
        if (region_cell_get(px, py) != 0xfe)
            continue;
        int up = 1, down = 1, cx = px;
        while (fill_cell(&sp, cx, py, r, &up, &down)) {
            n++;
            cx--;
        }
        sp = fill_corner(sp, (py % 2 != 0) ? cx + 1 : cx, py);
        up = down = 1;
        cx = px + 1;
        while (fill_cell(&sp, cx, py, r, &up, &down)) {
            n++;
            cx++;
        }
        sp = fill_corner(sp, (py % 2 != 0) ? cx : cx - 1, py);
    }
    return n;
}

/* Walks from `p` along `dir` (steps of 0x101131e4, kept as floats) to the first cell whose
 * value is not 0xff (none: -1 when it leaves the table); its centre into `at` */
static int link_end_walk(float px, float py, const float *dir, int16_t *at)
{
    volatile float x = px, y = py;
    for (;;) {
        x = (float)(dir[0] * (long double)G(float, 0x101131e4) + x);
        y = (float)(dir[1] * (long double)G(float, 0x101131e4) + y);
        int tx = (int32_t)x, ty = (int32_t)y, sx, sy;
        int32_t c = IsoVTilePos(g_iso, &tx, &ty, &sx, &sy);
        if (c < 0 || P(int32_t, TABLE, 0x14) <= c)
            return 0;
        if (P(uint8_t *, TABLE, 0x1c)[c] != 0xff) {
            at[0] = (int16_t)(sx + 0x20);
            at[1] = (int16_t)(sy + 0x10);
            return 1;
        }
    }
}

/* 0x10097ab0: each link's middle cell (+0x14) and its two ends where it meets the open
 * ground (+0xc from its first end on, +0x10 back from its second); 0 when a walk leaves
 * the table. Not reached by a test. */
int32_t __cdecl path_link_ends(void)
{
    for (int32_t k = 0; k < *(int32_t *)TABLE; k++) {
        uint8_t *e = P(uint8_t *, TABLE, 8) + k * 0x46c;
        int16_t x1 = P(int16_t, e, 4), y1 = P(int16_t, e, 6), x2 = P(int16_t, e, 8), y2 = P(int16_t, e, 10);
        P(int16_t, e, 0x14) = (int16_t)(((int32_t)x2 + x1) / 2);
        P(int16_t, e, 0x16) = (int16_t)(((int32_t)y2 + y1) / 2);
        int mx = P(int16_t, e, 0x14), my = P(int16_t, e, 0x16), sx, sy;
        IsoVTilePos(g_iso, &mx, &my, &sx, &sy);
        P(int16_t, e, 0x14) = (int16_t)(sx + 0x20);
        P(int16_t, e, 0x16) = (int16_t)(sy + 0x10);
        float a[2] = {(float)x1, (float)y1}, b[2] = {(float)x2, (float)y2}, dir[2];
        vec_direction(a, b, dir);
        if (!link_end_walk(a[0], a[1], dir, (int16_t *)(e + 0xc)))
            return 0;
        dir[0] = -dir[0];
        dir[1] = -dir[1];
        if (!link_end_walk(b[0], b[1], dir, (int16_t *)(e + 0x10)))
            return 0;
    }
    return 1;
}

/* 0x10097f8f: the cells link `e` crosses from its end +0xc to +0x10 (up to 128, 8 bytes
 * each at +0x6c: the cell, its centre; the count +0x6a); 0 when the walk leaves the map
 * (or finds none: "Error while building path table") */
int32_t __cdecl path_link_cells(uint8_t *e)
{
    int32_t n = 0;
    int16_t ax = P(int16_t, e, 0xc), ay = P(int16_t, e, 0xe), bx = P(int16_t, e, 0x10), by = P(int16_t, e, 0x12);
    int x = ax, y = ay, sx, sy;
    int32_t first = IsoVTilePos(g_iso, &x, &y, &sx, &sy);
    P(int32_t, e, 0x6c) = first;
    P(int16_t, e, 0x70) = (int16_t)(sx + 0x20);
    P(int16_t, e, 0x72) = (int16_t)(sy + 0x10);
    n = 1;
    x = bx;
    y = by;
    int32_t end = IsoVTilePos(g_iso, &x, &y, &sx, &sy);
    if (end != first) {
        float a[2] = {(float)ax, (float)ay}, b[2] = {(float)bx, (float)by}, dir[2];
        vec_direction(a, b, dir);
        volatile float cx = a[0], cy = a[1];
        int32_t last = first, c;
        do {
            do {
                if (n > 0x7f)
                    goto done;
                cx = (float)(dir[0] * (long double)G(float, 0x101131e4) + cx);
                cy = (float)(dir[1] * (long double)G(float, 0x101131e4) + cy);
                x = (int32_t)cx;
                y = (int32_t)cy;
                c = IsoVTilePos(g_iso, &x, &y, &sx, &sy);
                int32_t all = I(int32_t, 0x1a98) * I(int32_t, 0x1a9c);
                if (c < 0 || all <= c)
                    return 0;
            } while (last == c);
            P(int32_t, e, 0x6c + n * 8) = c;
            P(int16_t, e, 0x70 + n * 8) = (int16_t)(sx + 0x20);
            P(int16_t, e, 0x72 + n * 8) = (int16_t)(sy + 0x10);
            n++;
            last = c;
        } while (end != c);
    }
done:
    if (!n) {
        path_error((const char *)ORIG_PTR(0x101531ec), 0x566, (const char *)ORIG_PTR(0x101531c8), (const char *)ORIG_PTR(0x101531c0), 0);
        return 0;
    }
    P(int16_t, e, 0x6a) = (int16_t)n;
    return 1;
}

/* 0x10097f09: every link's cells; 0 when one fails */
int32_t __cdecl path_links_cells(void)
{
    for (int32_t k = 0; k < *(int32_t *)TABLE; k++)
        if (!path_link_cells(P(uint8_t *, TABLE, 8) + k * 0x46c))
            return 0;
    return 1;
}

/* 0x10096f0a: the open ground's regions (cells 0xfe, each filled as a region with the
 * links next to it, built in 0x1017c9f0 and copied to +0x10, 0x2a bytes each; their count
 * +0xc; "A region has > %d adjacent chokepoints" for more than 19). The count, or 0 (no
 * table, or "ERROR: Memory allocation"). Not reached by a test. */
int32_t __cdecl path_regions(void)
{
    uint8_t *t = TABLE;
    if (!t || !P(void *, t, 0x1c))
        return 0;
    if (P(void *, t, 0x10)) {
        winfree(P(void *, t, 0x10));
        P(void *, t, 0x10) = NULL;
    }
    for (int32_t r = 0; r < 0x80; r++) {
        REGION(r)[0] = 0;
        for (int i = 0; i < 0x14; i++)
            REGION(r)[i + 1] = -1;
    }
    int32_t n = 0;
    uint8_t *cells = P(uint8_t *, t, 0x1c);
    for (int32_t row = 0; row < P(int16_t, t, 0x18); row++)
        for (int32_t col = 0; col < P(int16_t, t, 0x1a); col++)
            if (cells[P(int16_t, t, 0x1a) * row + col] == 0xfe) {
                REGION(n)[0] = 0;
                region_fill(col, row, n);
                n++;
            }
    P(int32_t, t, 0xc) = n;
    P(uint8_t *, t, 0x10) = winmalloc((uint32_t)(n * 0x2a), 0);
    if (!P(void *, t, 0x10)) {
        OutputDebugStringA((const char *)ORIG_PTR(0x10153120));
        return 0;
    }
    for (int32_t r = 0; r < n; r++) {
        uint8_t *d = P(uint8_t *, t, 0x10) + r * 0x2a;
        P(int16_t, d, 0) = REGION(r)[0];
        memcpy(d + 2, REGION(r) + 1, 0x28);
        if (P(int16_t, d, 0) > 0x13) {
            char text[128];
            wsprintfA(text, (const char *)ORIG_PTR(0x1015316c), 0x13);
            message_box((int32_t)(intptr_t)GetActiveWindow(), text, (const char *)ORIG_PTR(0x101531b8), 0);
        }
    }
    return n;
}

/* 0x100981ec: the path table built for saving a scenario (not with sprites): the cells
 * filled, the links' neighbours cleared, then the bands, the links' neighbours, their ends,
 * their cells and the regions; 1, or 0 when a step fails. Not reached by a test. */
int32_t __cdecl choke_prepare(void)
{
    if (I(int32_t, 0x154))
        return 0;
    int32_t *t = (int32_t *)TABLE;
    if (t[7])
        path_table_fill((uint8_t *)(uintptr_t)t[7]);
    uint8_t *e = (uint8_t *)(uintptr_t)t[2];
    for (int32_t k = 0; k < t[0]; k++) {
        P(int16_t, e, 0x18 + k * 0x46c) = 0;
        for (int i = 0; i < 0x14; i++) {
            P(int16_t, e, k * 0x46c + i * 4 + 0x1a) = -1;
            P(int16_t, e, k * 0x46c + i * 4 + 0x1c) = -1;
        }
    }
    int32_t ok = path_mark_all();
    if (ok == 1)
        ok = path_link_all();
    if (ok == 1)
        ok = path_link_ends();
    if (ok == 1)
        ok = path_links_cells();
    if (ok == 1 && path_regions() < 1)
        ok = 0;
    return ok;
}
