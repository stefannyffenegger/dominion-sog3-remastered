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
#include "pathtable.h"

#define TABLE I(uint8_t *, 0xe113)
#define sector_cell_near ORIG(int32_t(__cdecl *)(int32_t, int32_t), 0x10098f27)
#define sector_table_grow ORIG(void(__cdecl *)(void), 0x1009984b)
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
