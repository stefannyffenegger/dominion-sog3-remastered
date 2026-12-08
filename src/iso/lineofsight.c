/* The game logic, 0x10076f60-0x100787e3: the units on a straight line, whether a straight
 * line between two units is clear (for shooting), walking the map cells in one of the eight
 * directions, the wall pieces' sprite table, and a few checks. */
#include "iso_core.h"
#include "display.h"
#include "walls.h"
#include "lineofsight.h"


#define STEP ((const int8_t *)ORIG_PTR(0x1013b468)) /* per direction: dx, dy on even rows, then odd */
#define CELL(x, y) IP(uint32_t *, 0x1934)[((uint32_t)(y) << (I(uint8_t, 0x1aa0) & 0x1f)) + (x)]

static uint8_t *unit_ptr(int32_t id) { return IPA(uint8_t *, ISO_UNITS, id); }

/* 0x100772d9: called with each cell a line visits; empty (a debug hook) */
void __cdecl line_visit(int32_t x, int32_t y)
{
    (void)x;
    (void)y;
}

/* 0x1007818a: whether a unit is a structure (types 0x40-0x9f). Not reached by a test. */
int32_t __cdecl is_structure(int16_t unit)
{
    uint8_t *u = unit_ptr(unit);
    return u && P(int32_t, u, 0xc) >= 0x40 && P(int32_t, u, 0xc) <= 0x9f;
}

/* 0x10077303: whether a unit is of types 0x40-0x43 (walls) */
int32_t __cdecl unit_is_wall(int16_t unit)
{
    uint8_t *u = unit_ptr(unit);
    return u && P(int32_t, u, 0xc) >= 0x40 && P(int32_t, u, 0xc) <= 0x43;
}

/* 0x10076f60: the units of `a`'s player on the straight line from unit `a` towards unit
 * `b` (in one of the eight directions, from unit_direction), up to 20 into `ids`: the map
 * cells are walked until `b`'s cell, `b` itself, or 20 steps. On a diagonal the first cell
 * is skipped unless `a` is a wall. The count (low 16 bits; ours has upper bits 0) */
uint32_t __cdecl units_on_line(uint32_t a, uint32_t b, int32_t *ids)
{
    int32_t n = 0;
    int16_t dir = unit_direction(a, b);
    uint8_t *ua = unit_ptr((int32_t)(a & 0xffff)), *ub = unit_ptr((int32_t)(b & 0xffff));
    int x = P(int16_t, ua, 0x52), y = P(int16_t, ua, 0x54), sx, sy;
    IsoVTilePos(g_iso, &x, &y, &sx, &sy);
    int tx = P(int16_t, ub, 0x52), ty = P(int16_t, ub, 0x54);
    IsoVTilePos(g_iso, &tx, &ty, &sx, &sy);
    int32_t steps = 0;
    if ((dir & 1) && !unit_is_wall((int16_t)a)) {
        x += STEP[PTR32_OFF(dir * 4 + ((uint32_t)y & 1) * 2)];
        y += STEP[PTR32_OFF(dir * 4 + ((uint32_t)y & 1) * 2 + 1)];
        steps++;
    }
    for (;;) {
        x += STEP[PTR32_OFF(dir * 4 + ((uint32_t)y & 1) * 2)];
        y += STEP[PTR32_OFF(dir * 4 + ((uint32_t)y & 1) * 2 + 1)];
        line_visit(x, y);
        uint32_t id = CELL(x, (uint32_t)y) >> 16 & 0xfff;
        if (id == (b & 0xffff))
            break;
        if (id && n < 0x14) {
            uint8_t *u = unit_ptr((int32_t)id);
            if (u && P(uint8_t, ua, 0x14) == P(uint8_t, u, 0x14))
                ids[n++] = (int32_t)id;
        }
        steps++;
        if (steps > 0x13 || (tx == x && ty == y))
            break;
    }
    return (uint16_t)n;
}

/* 0x1007735c: grows the wall pieces' sprite table (iso+0x1b13, 0xe bytes each) to its new
 * count (iso+0xe11b) and loads a sprite (resource iso+0xd6c7) for each entry from `from` on;
 * entry `from` gets +10 bit 0. When the memory runs out the count goes back by 50 (and 1 is
 * returned all the same); 0 when a sprite fails to load */
int32_t __cdecl pieces_grow(int32_t from)
{
    IP_SET(void *, 0x1b13, winrealloc(IP(void *, 0x1b13), (SIZE_T)(I(int32_t, 0xe11b) * 0xe), 1));
    if (!IP(void *, 0x1b13)) {
        I(int32_t, 0xe11b) -= 0x32;
        return 1;
    }
    uint32_t res = I(uint32_t, 0xd6c7);
    for (int16_t k = (int16_t)from; k < I(int32_t, 0xe11b); k++) {
        uint8_t *e = IP(uint8_t *, 0x1b13) + k * 0xe;
        P(uint32_t, e, 2) = RtCopy(IP(void *, ISO_APP), res);
        RtLoad(IP(void *, ISO_APP), P(uint32_t, e, 2));
        PP_SET(void *, e, 6, PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), P(uint32_t, e, 2)), 1));
        if (!PP(void *, e, 6) || RtGetResType(IP(void *, ISO_APP), P(uint32_t, e, 2)) != 0x14)
            return 0;
        SpriteSetProcessMsgs(IP(void *, ISO_HSL), PP(void *, e, 6), 0);
        I(uint32_t, 0x1858) = P(uint32_t, e, 2);
    }
    P(uint32_t, IP(uint8_t *, 0x1b13), 10 + from * 0xe) |= 1;
    return 1;
}

/* 0x10077784: whether a cell is on the map */
int32_t __cdecl map_cell_valid(int32_t x, int32_t y)
{
    return x >= 0 && x < I(int32_t, ISO_MAP_W) && y >= 0 && y < I(int32_t, ISO_MAP_H);
}

/* 0x100777dc: a cell marked with bit 15 loses its bits 0, 1, 14 and 15 */
void __cdecl cell_unmark(int32_t x, int32_t y)
{
    line_visit(x, y);
    uint32_t *c = &CELL(x, (uint32_t)y);
    if (*c >> 15 & 1)
        *c &= ~(uint32_t)0xc003;
}

/* 0x100775c1: unmarks the four cells beside (x, y) that are 1 and 3 directions either way
 * from `dir` */
void __cdecl cells_unmark_beside(int32_t x, uint32_t y, int16_t dir)
{
    static const int16_t turn[4] = {1, 3, -3, -1};
    for (int k = 0; k < 4; k++) {
        uint16_t d = (uint16_t)(dir + turn[k]) & 7;
        int32_t dx = STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4)], dy = STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4 + 1)];
        if (map_cell_valid(dx + x, (int32_t)(dy + y)) == 1)
            cell_unmark(dx + x, (int32_t)(dy + y));
    }
}

static int32_t route_kind(int16_t unit, int16_t dir, int32_t kind)
{
    int32_t r = P(int16_t, unit_ptr(unit), 0x372 + dir * 2);
    return r >= 0 && r < I(int32_t, 0xe11f) && P(int32_t, IP(uint8_t *, 0xe123), r * 0x86) == kind;
}

/* 0x100778fb, 0x10077aa1: whether the unit's route record for a direction (+0x372) is of
 * kind 1 or 2 */
int32_t __cdecl unit_route_kind1(int16_t unit, int16_t dir) { return route_kind(unit, dir, 1); }
int32_t __cdecl unit_route_kind2(int16_t unit, int16_t dir) { return route_kind(unit, dir, 2); }

/* 0x10077b2b: the post at the other end of a unit's route record for a direction (+0x372;
 * the record's +4 and +6 are its two posts), or 0xffff. Only the low 16 bits count; the
 * original's upper bits are left over, ours are 0 */
uint32_t __cdecl route_neighbour(int16_t unit, int16_t dir)
{
    int32_t r = P(int16_t, unit_ptr(unit), 0x372 + dir * 2);
    if (r >= 0 && r < I(int32_t, 0xe11f)) {
        uint8_t *rec = IP(uint8_t *, 0xe123) + r * 0x86;
        if (P(int32_t, rec, 0)) {
            if (P(int16_t, rec, 4) == unit)
                return P(uint16_t, rec, 6);
            if (P(int16_t, rec, 6) == unit)
                return P(uint16_t, rec, 4);
        }
    }
    return 0xffff;
}

static uint32_t step_cell(int32_t x, uint32_t y, int16_t dir)
{
    uint16_t d = (uint16_t)dir & 7;
    int32_t nx = (int16_t)((int16_t)STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4)] + (int16_t)x);
    int32_t ny = (int16_t)((int16_t)STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4 + 1)] + (int16_t)y);
    return CELL(nx, ny);
}

/* 0x1007831e: whether the cells beside (x, y), turned one direction either way from `dir`,
 * are blocked (bit 14) */
int32_t __cdecl line_side_blocked(int32_t x, uint32_t y, int16_t dir)
{
    uint16_t d = (uint16_t)(dir + 1) & 7;
    int32_t dx = STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4)], dy = STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4 + 1)];
    line_visit(dx + x, (int32_t)(dy + y));
    if (CELL(dx + x, dy + y) >> 14 & 1)
        return 1;
    d = (uint16_t)(dir - 1) & 7;
    dx = STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4)];
    dy = STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4 + 1)];
    line_visit(dx + x, (int32_t)(dy + y));
    return CELL(dx + x, dy + y) >> 14 & 1;
}

/* 0x100781e6: walking from (x1, y1) in direction `dir` towards (x2, y2), whether a step
 * squeezes between blocked cells on both sides (up to 20 steps, stopping one short) */
int32_t __cdecl line_squeezed(int32_t x1, uint32_t y1, int32_t x2, uint32_t y2, int16_t dir)
{
    uint16_t back = (uint16_t)(dir - 4) & 7;
    int32_t x = x1 + STEP[PTR32_OFF(dir * 4 + (y1 & 1) * 2)];
    uint32_t y = y1 + STEP[PTR32_OFF(dir * 4 + (y1 & 1) * 2 + 1)];
    if (x == x2 && y2 == y)
        return 1;
    int8_t bx = STEP[PTR32_OFF((int16_t)back * 4 + (y2 & 1) * 2)], by = STEP[PTR32_OFF((int16_t)back * 4 + (y2 & 1) * 2 + 1)];
    for (int k = 2; k < 0x14; k++) {
        if (x == x2 + bx && y2 + by == y)
            break;
        if (line_side_blocked(x, y, dir) == 1)
            return 1;
        int32_t sx = STEP[PTR32_OFF(dir * 4 + (y & 1) * 2)], sy = STEP[PTR32_OFF(dir * 4 + (y & 1) * 2 + 1)];
        x += sx;
        y += sy;
    }
    return 0;
}

/* 0x10077c54: whether `unit` has a clear straight line to `target` (one of the eight
 * directions, at most 20 cells). Along an axis no cell may be blocked (bits 14, 0) or have
 * a structure on either side; diagonally, raised cells (bit 15) are stepped over. 1 only if
 * the target is reached after at least one step */
int32_t __cdecl unit_fire_line_clear(uint32_t unit, uint32_t target)
{
    uint32_t dir32 = (uint32_t)(uint16_t)unit_direction(unit, target);
    int16_t dir = (int16_t)dir32;
    int16_t u16 = (int16_t)unit;
    int32_t tid = (int16_t)target;
    if (unit_route_kind1(u16, dir) == 1)
        return 0;
    uint8_t *u = unit_ptr(u16), *t = unit_ptr((int16_t)target);
    int x = P(int16_t, u, 0x52), tx2, ty2;
    uint32_t y = (uint32_t)(int32_t)P(int16_t, u, 0x54);
    IsoVTilePos(g_iso, &x, (int *)&y, &tx2, &ty2);
    int x2 = P(int16_t, t, 0x52);
    uint32_t y2 = (uint32_t)(int32_t)P(int16_t, t, 0x54);
    IsoVTilePos(g_iso, &x2, (int *)&y2, &tx2, &ty2);
    int32_t n = 0;
    if (!(dir32 & 1)) {
        if (line_squeezed(x, y, x2, y2, dir))
            return 0;
        do {
            int32_t sx = STEP[PTR32_OFF(dir * 4 + (y & 1) * 2)], sy = STEP[PTR32_OFF(dir * 4 + (y & 1) * 2 + 1)];
            x += sx;
            y += sy;
            line_visit(x, (int32_t)y);
            uint32_t c = CELL(x, y);
            if ((int32_t)(c >> 16 & 0xfff) == tid)
                return n >= 1;
            if ((c >> 14 & 1) || (c & 1))
                return 0;
            for (int side = 1; side >= -1; side -= 2) {
                uint32_t s = step_cell(x, y, (int16_t)(dir + side));
                uint32_t who = s >> 16 & 0xfff;
                if (who && (int32_t)who != tid && is_structure((int16_t)((uint16_t)(s >> 16) & 0xfff)) == 1)
                    return 0;
            }
            n++;
        } while (n < 0x14 && (x != x2 || y != y2));
    } else {
        if (!unit_is_wall(u16)) {
            int32_t sx = STEP[PTR32_OFF(dir * 4 + (y & 1) * 2)], sy = STEP[PTR32_OFF(dir * 4 + (y & 1) * 2 + 1)];
            x += sx;
            y += sy;
            n++;
        }
        do {
            int32_t sx = STEP[PTR32_OFF(dir * 4 + (y & 1) * 2)], sy = STEP[PTR32_OFF(dir * 4 + (y & 1) * 2 + 1)];
            x += sx;
            y += sy;
            line_visit(x, (int32_t)y);
            uint32_t c = CELL(x, y);
            if (!(c >> 15 & 1)) {
                if ((int32_t)(c >> 16 & 0xfff) == tid)
                    return n >= 1;
                if ((c >> 14 & 1) || (c & 1))
                    return 0;
            } else {
                sx = STEP[PTR32_OFF(dir * 4 + (y & 1) * 2)];
                sy = STEP[PTR32_OFF(dir * 4 + (y & 1) * 2 + 1)];
                x += sx;
                y += sy;
                line_visit(x, (int32_t)y);
                c = CELL(x, y);
                if ((int32_t)(c >> 16 & 0xfff) == tid)
                    return 1;
            }
            n++;
        } while (n < 0x14 && (x != x2 || y != y2));
    }
    return 0;
}

/* 0x10077985: whether a wall segment (+0xe123, 0x86 bytes, +0xe11f of them; in use, ends
 * +4 and +6) joins posts `a` and `b`. Not reached by a test. */
int32_t __cdecl wall_pair_linked(int16_t a, int16_t b)
{
    for (int32_t i = 0; i < I(int32_t, 0xe11f); i++) {
        uint8_t *g = IP(uint8_t *, 0xe123) + i * 0x86;
        if (P(int32_t, g, 0) && (P(int16_t, g, 4) == a || P(int16_t, g, 6) == a) &&
            (P(int16_t, g, 4) == b || P(int16_t, g, 6) == b))
            return 1;
    }
    return 0;
}

/* 0x10078453: the wall post (`unit_is_post`) found walking from cell (x, y) in direction
 * `dir`, up to 19 cells while on the map; 0xffff for none. From a cell with flag bit 15 it
 * first moves to a neighbour with bit 14 but not 15 whose cells in `dir` and its opposite
 * are on the map and one of them has bit 14 but not 15 (none: 0xffff). Not reached by a
 * test. */
uint16_t __cdecl wall_post_along(int32_t x, uint32_t y, int16_t dir)
{
#define WD(d, row, k) STEP[PTR32_OFF((d) * 4 + ((row) & 1) * 2 + (k))]
#define OPEN(c) (((c) >> 14 & 1) && !((c) >> 15 & 1))
    line_visit(x, (int32_t)y);
    if (CELL(x, y) >> 15 & 1) {
        int found = 0;
        for (int16_t d = 0; d < 8; d++) {
            int32_t nx = WD(d, y, 0) + x;
            uint32_t ny = (uint32_t)(WD(d, y, 1) + (int32_t)y);
            if (map_cell_valid(nx, (int32_t)ny) != 1)
                continue;
            line_visit(nx, (int32_t)ny);
            if (!OPEN(CELL(nx, ny)))
                continue;
            int16_t back = (int16_t)((dir - 4) & 7);
            int8_t ax = WD(dir, ny, 0), ay = WD(dir, ny, 1), bx = WD(back, ny, 0), by = WD(back, ny, 1);
            if (map_cell_valid(ax + nx, (int32_t)(ay + ny)) == 1 && map_cell_valid(bx + nx, (int32_t)(by + ny)) == 1) {
                uint32_t c1 = CELL(ax + nx, ay + ny), c2 = CELL(bx + nx, by + ny);
                if (OPEN(c1) || OPEN(c2)) {
                    found = 1;
                    x = nx;
                    y = ny;
                    break;
                }
            }
        }
        if (!found)
            return 0xffff;
    }
    int32_t cx = x + WD(dir, y, 0);
    uint32_t cy = (uint32_t)(WD(dir, y, 1) + (int32_t)y);
    for (int32_t n = 1; n < 0x14; n++) {
        if (map_cell_valid(cx, (int32_t)cy) != 1)
            break;
        line_visit(cx, (int32_t)cy);
        uint32_t c = CELL(cx, cy);
        if ((c >> 16 & 0xfff) && unit_is_post((int16_t)(c >> 16 & 0xfff)))
            return (uint16_t)(c >> 16 & 0xfff);
        cx += WD(dir, cy, 0);
        cy = (uint32_t)(WD(dir, cy, 1) + (int32_t)cy);
    }
    return 0xffff;
#undef WD
#undef OPEN
}
