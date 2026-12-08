/* The game logic, 0x100787e3-0x10079568: a wall post next to a cell, wall segments between two of a player's wall posts:
 * a record (0x86 bytes, at 0xe123, 0xe11f of them) with the two posts, the direction and
 * up to 20 cells with their wall pieces. */
#include "iso_core.h"
#include "netbatch.h"
#include "display.h"
#include "damage.h"
#include "intfwave.h"
#include "lineofsight.h"
#include "power.h"
#include "recon.h"
#include "unitrel.h"
#include "footprint.h"
#include "walls.h"
#include "posttick.h"
#include "wallunits.h"
#include "strfmt.h"
#include "platform.h"

#define STEP ((const int8_t *)ORIG_PTR(0x1013b468))
#define SEGS IP(uint8_t *, 0xe123)
#define SEGS_SET(v_) IP_SET(uint8_t *, 0xe123, v_)
#define SEG_N I(int32_t, 0xe11f)


static uint8_t *unit_ptr(int32_t id) { return IPA(uint8_t *, ISO_UNITS, id); }

/* 0x100787e3: whether a unit is a structure of types 0x40-0x4f */
int32_t __cdecl unit_is_post(int16_t unit)
{
    uint8_t *u = unit_ptr(unit);
    return u && P(int32_t, u, 0xc) >= 0x40 && P(int32_t, u, 0xc) <= 0x4f;
}

#define CELL(x, y) IP(uint32_t *, 0x1934)[((uint32_t)(y) << (I(uint8_t, 0x1aa0) & 0x1f)) + (x)]
#define CELL_ID(c) ((c) >> 16 & 0xfff)

/* is the unit in a cell a wall post whose route record faces back along `d`? */
static int post_facing(uint32_t c, int32_t d)
{
    return CELL_ID(c) && unit_is_post((int16_t)CELL_ID(c)) && unit_route_kind1((int16_t)CELL_ID(c), (int16_t)((d - 4) & 7)) == 1;
}

/* 0x1007883c: the wall post a wall cell (x, y) belongs to, and in `dir` (a short) the
 * direction towards it; -1 (0xffff) and -1 if none. A marked cell (bit 15) first looks at its
 * eight neighbours: an unmarked wall cell (bit 14) is moved to, a post facing back is taken.
 * Then the neighbours of the cell reached are searched the same way, noting the directions
 * of unmarked wall cells, and along each of those up to 19 cells for any post. Only the low 16
 * bits of the result count; the original's upper bits are left over, ours are 0 */
uint32_t __cdecl wall_post_near(int32_t x, uint32_t y, int16_t *dir)
{
    int16_t found = -1, n = 0, ways[8];
    *dir = -1;
    line_visit(x, (int32_t)y);
    if (CELL(x, y) >> 15 & 1) {
        /* when nothing is found the original walks the neighbours once more, only calling
         * the empty line_visit */
        for (int16_t d = 0; d < 8; d++) {
            int32_t nx = STEP[PTR32_OFF((y & 1) * 2 + d * 4)] + x;
            uint32_t ny = (uint32_t)(STEP[PTR32_OFF((y & 1) * 2 + d * 4 + 1)] + (int32_t)y);
            if (map_cell_valid(nx, (int32_t)ny) != 1)
                continue;
            line_visit(nx, (int32_t)ny);
            uint32_t c = CELL(nx, ny);
            if ((c >> 14 & 1) && !(c >> 15 & 1)) {
                x = nx;
                y = ny;
                break;
            }
            if (post_facing(c, d)) {
                found = (int16_t)CELL_ID(c);
                *dir = d;
                break;
            }
        }
    }
    if (found < 0) {
        for (int16_t d = 0; d < 8; d++) {
            int32_t nx = STEP[PTR32_OFF((y & 1) * 2 + d * 4)] + x;
            uint32_t ny = (uint32_t)(STEP[PTR32_OFF((y & 1) * 2 + d * 4 + 1)] + (int32_t)y);
            if (map_cell_valid(nx, (int32_t)ny) != 1)
                continue;
            line_visit(nx, (int32_t)ny);
            uint32_t c = CELL(nx, ny);
            if ((c >> 14 & 1) && !(c >> 15 & 1))
                ways[n++] = d;
            if (post_facing(c, d)) {
                found = (int16_t)CELL_ID(c);
                *dir = d;
                break;
            }
        }
    }
    if (found < 0) {
        for (int16_t k = 0; k < n; k++) {
            int16_t d = ways[k];
            int32_t nx = x + STEP[PTR32_OFF(d * 4 + (y & 1) * 2)];
            uint32_t ny = y + (uint32_t)(int32_t)STEP[PTR32_OFF(d * 4 + (y & 1) * 2 + 1)];
            for (int32_t steps = 1; steps <= 0x13 && map_cell_valid(nx, (int32_t)ny) == 1; steps++) {
                line_visit(nx, (int32_t)ny);
                uint32_t c = CELL(nx, ny);
                if (CELL_ID(c) && unit_is_post((int16_t)CELL_ID(c))) {
                    found = (int16_t)CELL_ID(c);
                    *dir = d;
                    break;
                }
                nx += STEP[PTR32_OFF(d * 4 + (ny & 1) * 2)];
                ny += (uint32_t)(int32_t)STEP[PTR32_OFF(d * 4 + (ny & 1) * 2 + 1)];
            }
            if (found > 0)
                break;
        }
    }
    return (uint16_t)found;
}

/* 0x10079430: a free segment record (in use 0, no posts), or a new one: the table grows by
 * 50. -1 if out of memory */
int16_t __cdecl wall_segment_alloc(void)
{
    int16_t k;
    for (k = 0; (int32_t)k < SEG_N; k++)
        if (!P(int32_t, SEGS, k * 0x86) && !P(int16_t, SEGS, k * 0x86 + 4) && !P(int16_t, SEGS, k * 0x86 + 6))
            return k;
    int32_t old = SEG_N;
    SEG_N += 0x32;
    SEGS_SET(winrealloc(SEGS, (SIZE_T)(SEG_N * 0x86), 1));
    return SEGS ? (int16_t)old : -1;
}

/* 0x10078fa5: builds the wall segment from post `a` to post `b` along a clear straight line:
 * splits the posts' existing segments in that direction, reuses a matching one or takes a
 * new record, and fills in the cells with their wall pieces. The record, or -1 */
int16_t __cdecl wall_segment_build(uint32_t a, uint32_t b)
{
    if (!unit_fire_line_clear(a, b))
        return -1;
    uint8_t *ua = unit_ptr((int16_t)a), *ub = unit_ptr((int16_t)b);
    uint16_t dir = (uint16_t)unit_direction(a, b);
    uint16_t back = (uint16_t)(dir - 4) & 7;
    int16_t seg;
    if (unit_route_kind2((int16_t)a, (int16_t)dir) == 1 || unit_route_kind2((int16_t)b, (int16_t)back) == 1) {
        int16_t n = (int16_t)route_neighbour((int16_t)a, (int16_t)dir);
        if (n > 0 && (int16_t)b != n)
            route_split(a, (uint16_t)n, 1);
        n = (int16_t)route_neighbour((int16_t)b, (int16_t)back);
        if (n > 0 && (int16_t)a != n)
            route_split(b, (uint16_t)n, 1);
        seg = (int16_t)segment_find((int16_t)a, (int16_t)b);
        if (seg < 0 && (seg = wall_segment_alloc()) < 0)
            return -1;
    } else if ((seg = wall_segment_alloc()) < 0) {
        return -1;
    }
    uint8_t *r = SEGS + seg * 0x86;
    P(int16_t, r, 4) = (int16_t)a;
    P(int16_t, r, 6) = (int16_t)b;
    P(int32_t, r, 10) = 0;
    int x = P(int16_t, ua, 0x52), tx, ty;
    uint32_t y = (uint32_t)(int32_t)P(int16_t, ua, 0x54);
    IsoVTilePos(g_iso, &x, (int *)&y, &tx, &ty);
    int x2 = P(int16_t, ub, 0x52);
    uint32_t y2 = (uint32_t)(int32_t)P(int16_t, ub, 0x54);
    IsoVTilePos(g_iso, &x2, (int *)&y2, &tx, &ty);
    int32_t n = 0;
    int16_t d = (int16_t)dir;
    int32_t sx = STEP[PTR32_OFF(d * 4 + (y & 1) * 2)], sy = STEP[PTR32_OFF(d * 4 + (y & 1) * 2 + 1)];
    x += sx;
    y += sy;
    uint32_t owner = ((uint32_t)(uintptr_t)ua & 0xffff0000) | P(uint8_t, ua, 0x14);
    do {
        if (x2 == x && y2 == y)
            break;
        int16_t piece = wall_piece_at(x, y, dir, owner);
        if (piece < 0)
            break;
        r = SEGS + seg * 0x86;
        P(int16_t, r, 0xe + n * 6) = piece;
        P(int16_t, r, 0x10 + n * 6) = (int16_t)x;
        P(int16_t, r, 0x12 + n * 6) = (int16_t)y;
        sx = STEP[PTR32_OFF(d * 4 + (y & 1) * 2)];
        sy = STEP[PTR32_OFF(d * 4 + (y & 1) * 2 + 1)];
        x += sx;
        y += sy;
        n++;
    } while (n < 0x14);
    r = SEGS + seg * 0x86;
    if (n < 1) {
        memset(r, 0, 0x86);
    } else {
        P(int32_t, r, 0) = 1;
        P(uint16_t, r, 8) = dir;
        P(int32_t, r, 10) = n;
        P(int16_t, ua, 0x372 + d * 2) = seg;
        P(int16_t, ub, 0x372 + (int16_t)back * 2) = seg;
    }
    return seg;
}

/* 0x10078f1e: the units standing between two posts take 50% damage from the first's
 * player */
void __cdecl wall_crush_between(uint8_t *a, uint8_t *b)
{
    int32_t ids[20];
    int32_t n = units_between(a, b, ids);
    for (int32_t k = 0; k < n; k++) {
        uint8_t *u = unit_ptr(ids[k]);
        if (u)
            unit_take_damage(u, ((uint32_t)(uintptr_t)a & 0xffff0000) | P(uint8_t, a, 0x14), 0x32);
    }
}

/* 0x10078dd5: connects two of a player's wall posts (both with walls, +0x42, and not
 * flagged +0x3e bit 12); with `check`, not when they are too close. The units in between
 * are crushed, and in mission state 4 the player hears message 0x26. 1 if connected */
int32_t __cdecl walls_connect(uint32_t a, uint32_t b, uint32_t unused, int check)
{
    (void)unused;
    uint8_t *ua = unit_ptr(a & 0xffff), *ub = unit_ptr(b & 0xffff);
    if (!ua || !ub || P(uint8_t, ub, 0x14) != P(uint8_t, ua, 0x14))
        return 0;
    if (!P(int16_t, ua, 0x42) || (P(uint32_t, ua, 0x3e) >> 12 & 1) || !P(int16_t, ub, 0x42) ||
        (P(uint32_t, ub, 0x3e) >> 12 & 1))
        return 0;
    if (check == 1 && posts_too_close(ua, ub) == 1)
        return 0;
    if (wall_segment_build(a, b) >= 0) {
        wall_crush_between(ua, ub);
        if (I(int32_t, 0x17f5) == 4)
            player_announce(P(uint8_t, ua, 0x14), 0x26, 1);
    }
    return 1;
}

/* ---- 0x10079669-0x10079c6c (part 81): wall pieces ---- */

#define PIECES_SET(v_) IP_SET(uint8_t *, 0x1b13, v_)
#define PIECES IP(uint8_t *, 0x1b13) /* 0xe bytes each: the sprite (+6), flags (+10: bit 0 in use,
                                       bits 1-8 the player, bits 9-11 the direction) */

/* 0x100798c3: a free wall piece (marked in use), or 50 more pieces. -1 if none */
int16_t __cdecl wall_piece_alloc(void)
{
    int16_t k;
    for (k = 0; (int32_t)k < I(int32_t, 0xe11b); k++)
        if (!(P(uint8_t, PIECES, 10 + k * 0xe) & 1)) {
            P(uint32_t, PIECES, 10 + k * 0xe) |= 1;
            return k;
        }
    int32_t old = I(int32_t, 0xe11b);
    I(int32_t, 0xe11b) += 0x32;
    return pieces_grow(old) == 1 ? (int16_t)old : -1;
}

/* 0x1007999f: marks a cell as walled: blocked (bit 0, bit 14), not bits 1 and 15 */
void __cdecl wall_cell_set(int32_t x, int32_t y)
{
    line_visit(x, y);
    uint32_t *c = &IP(uint32_t *, 0x1934)[(y << (I(uint8_t, 0x1aa0) & 0x1f)) + x];
    *c |= 1;
    *c &= 0xfffffffd;
    *c |= 0x4000;
    *c &= 0xffff7fff;
}

/* 0x10079bd6: marks a free neighbour cell of a wall as blocked and raised (bits 0, 14, 15) */
void __cdecl wall_side_cell_set(int32_t x, int32_t y)
{
    line_visit(x, y);
    uint32_t *c = &IP(uint32_t *, 0x1934)[(y << (I(uint8_t, 0x1aa0) & 0x1f)) + x];
    if (!(*c & 1) && !(*c >> 14 & 1)) {
        *c |= 1;
        *c &= 0xfffffffd;
        *c |= 0x4000;
        *c |= 0x8000;
    }
}

/* 0x10079a13: for a wall piece in an even direction, the four cells beside it (directions +1, +3, -3,
 * -1) that are on the map */
void __cdecl wall_sides_set(int32_t x, uint32_t y, int16_t dir)
{
    static const int turns[] = { 1, 3, -3, -1 };
    for (int k = 0; k < 4; k++) {
        uint16_t d = (uint16_t)(dir + turns[k]) & 7;
        int32_t dx = STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4)], dy = STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4 + 1)];
        if (map_cell_valid(dx + x, (int32_t)(dy + y)) == 1)
            wall_side_cell_set(dx + x, (int32_t)(dy + y));
    }
}

/* 0x10079669: places a wall piece of `owner` (low byte) facing `dir` at cell (x, y): its
 * cell is walled, its sprite placed (mirrored for directions 1 and 5) and shown, and for
 * even directions the cells beside it are blocked. The piece, or 0 when none is free (the
 * original returned 0 there too) */
int16_t __cdecl wall_piece_at(int32_t x, uint32_t y, uint16_t dir, uint32_t owner)
{
    int16_t k = wall_piece_alloc();
    if (k < 0)
        return 0;
    uint8_t *p = PIECES + k * 0xe;
    P(uint32_t, p, 10) = (P(uint32_t, p, 10) & 0xfffffe01) | (owner & 0xff) * 2;
    P(uint32_t, p, 10) = (P(uint32_t, p, 10) & 0xfffff1ff) | ((uint32_t)(int32_t)(int16_t)dir & 7) << 9;
    wall_cell_set(x, (int32_t)y);
    void *s = PP(void *, p, 6);
    SpriteEmptyQueue(IP(void *, ISO_HSL), s);
    SpriteSetPosition(IP(void *, ISO_HSL), s, (int)((y & 1) * 0x20 + x * 0x40 - I(uint32_t, 0xd709) + 0x20),
                      (int)(y * 0x10 - I(uint32_t, 0xd71e) + 0x10), 0);
    SpriteSetLevel(IP(void *, ISO_HSL), s, (int32_t)(y * 0x10 - I(uint32_t, 0xd71e) + 10000));
    SpriteSetFlip(IP(void *, ISO_HSL), s, (int16_t)dir == 1 || (int16_t)dir == 5, 0);
    SpriteSetProcessMsgs(IP(void *, ISO_HSL), s, 1);
    wall_piece_frame(k);
    if (!((int16_t)dir & 1))
        wall_sides_set(x, y, (int16_t)dir);
    return k;
}

/* ---- 0x1007aa2b-0x1007c3c8 (part 82) ---- */

#define MSG_STOP ((uint32_t *)ORIG_PTR(0x10157334))
#define MSG_ANIM ((uint32_t *)ORIG_PTR(0x101572c0))
#define MSG_LOOP ((uint32_t *)ORIG_PTR(0x10157338))

/* 0x10079568: the segment record joining posts `a` and `b` (either way round), or -1
 * (0xffff). Only the low 16 bits count; the original's upper bits are left over, ours are 0 */
uint32_t __cdecl segment_find(int16_t a, int16_t b)
{
    for (int16_t k = 0; k < SEG_N; k++) {
        uint8_t *r = SEGS + k * 0x86;
        if ((P(int16_t, r, 4) == a && P(int16_t, r, 6) == b) || (P(int16_t, r, 4) == b && P(int16_t, r, 6) == a))
            return (uint16_t)k;
    }
    return 0xffff;
}

/* 0x1007a029: a cell loses its wall bits (0, 1, 14 and 15) */
void __cdecl wall_cell_clear(int32_t x, int32_t y)
{
    line_visit(x, y);
    CELL(x, (uint32_t)y) &= ~(uint32_t)0xc003;
}

/* 0x10079ffd: frees wall piece `k` (+10 bit 0) */
void __cdecl wall_piece_free(int16_t k) { P(uint32_t, IP(uint8_t *, 0x1b13), 10 + k * 0xe) &= 0xfffffffe; }

/* 0x10079f0a: removes the wall piece of a segment's cell entry (+0 the piece, +2/+4 the
 * cell): the cell is cleared (in an even direction also the cells beside it), the sprite
 * hidden and stopped, the piece freed */
void __cdecl wall_piece_remove(int16_t *e, uint16_t dir)
{
    wall_cell_clear(e[1], e[2]);
    if (!(dir & 1))
        cells_unmark_beside(e[1], (uint32_t)(int32_t)e[2], (int16_t)dir);
    void *sp = PP(void *, IP(uint8_t *, 0x1b13), 6 + e[0] * 0xe);
    SpriteEmptyQueue(IP(void *, ISO_HSL), sp);
    SpriteHide(IP(void *, ISO_HSL), sp, 1);
    SpriteSetProcessMsgs(IP(void *, ISO_HSL), sp, 0);
    wall_piece_free(e[0]);
}

/* 0x1007a090: marks again the cells around a post's walls: for each direction with a route
 * record of kind 1, in an even direction the cells one direction either way, in an odd one
 * the cell in that direction */
void __cdecl post_mark_sides(int16_t post)
{
    for (int16_t d = 0; d < 8; d++) {
        if (unit_route_kind1(post, d) != 1)
            continue;
        uint8_t *u = unit_ptr(post);
        int x = P(int16_t, u, 0x52), y = P(int16_t, u, 0x54), a, b;
        IsoVTilePos(g_iso, &x, &y, &a, &b);
        uint32_t py = (uint32_t)y;
        if (!(d & 1)) {
            uint16_t t = (uint16_t)(d + 1) & 7;
            wall_side_cell_set(STEP[PTR32_OFF((py & 1) * 2 + (int16_t)t * 4)] + x, (int32_t)(STEP[PTR32_OFF((py & 1) * 2 + (int16_t)t * 4 + 1)] + py));
            t = (uint16_t)(d - 1) & 7;
            wall_side_cell_set(STEP[PTR32_OFF((py & 1) * 2 + (int16_t)t * 4)] + x, (int32_t)(STEP[PTR32_OFF((py & 1) * 2 + (int16_t)t * 4 + 1)] + py));
        } else {
            wall_cell_set(STEP[PTR32_OFF((py & 1) * 2 + d * 4)] + x, (int32_t)(STEP[PTR32_OFF((py & 1) * 2 + d * 4 + 1)] + py));
        }
    }
}

/* 0x10079c6c: takes down the wall between posts `a` and `b`: a standing segment (kind 1)
 * loses its pieces. With `remove` 1 the record is freed and both posts forget the route;
 * otherwise it becomes kind 2. Then the cells around both posts are marked again */
void __cdecl route_split(uint32_t a, uint32_t b, int32_t remove)
{
    int16_t seg = (int16_t)segment_find((int16_t)a, (int16_t)b);
    if (seg < 0)
        return;
    unit_direction(a, b);
    uint8_t *r = SEGS + seg * 0x86;
    if (P(int32_t, r, 0) == 1) {
        uint16_t dir = P(uint16_t, r, 8);
        int32_t n = P(int32_t, r, 10);
        for (int32_t k = 0; k < n; k++)
            wall_piece_remove((int16_t *)(SEGS + seg * 0x86 + k * 6 + 0xe), dir);
        P(int32_t, SEGS + seg * 0x86, 10) = 0;
    }
    if (remove == 1) {
        r = SEGS + seg * 0x86;
        P(int32_t, r, 0) = 0;
        P(int16_t, r, 4) = 0;
        P(int16_t, r, 6) = 0;
        uint8_t *ua = unit_ptr((int16_t)a), *ub = unit_ptr((int16_t)b);
        int16_t d = unit_direction(a, b);
        P(int16_t, ua, 0x372 + d * 2) = -1;
        P(int16_t, ub, 0x372 + (int16_t)((uint16_t)(d - 4) & 7) * 2) = -1;
    } else {
        P(int32_t, SEGS + seg * 0x86, 0) = 2;
    }
    post_mark_sides((int16_t)a);
    post_mark_sides((int16_t)b);
}

/* 0x1007a5f1: a wall post is going: its power is taken off, and in each of the four axes
 * the walls on both sides come down. Where it had walls on both sides of an axis, the two
 * posts at their far ends are joined directly when they belong to the same player and both
 * have walls on (+0x42) and are not flagged +0x3e bit 12. When walls came down on one side
 * only and the post's player is not allied to the local player, the map is scouted again.
 * The two ends are passed as 32-bit reads of a short array, as in the original: the upper
 * half is the next entry, and for the last axis the low half of the count after the array */
void __cdecl post_removed(uint32_t post)
{
    uint16_t ends[10];
    memset(ends, 0, sizeof ends);
    power_structure_removed(post);
    int32_t lone = 0;
    for (int16_t d = 0; d < 4; d++) {
        uint16_t back = (uint16_t)(d - 4) & 7;
        uint32_t na = route_neighbour((int16_t)post, d);
        int32_t a = (int16_t)na;
        if (a > 0 && a < 2000) {
            route_split(post, (uint32_t)a, 1);
            lone++;
        }
        uint32_t nb = route_neighbour((int16_t)post, (int16_t)back);
        int32_t b = (int16_t)nb;
        if (b > 0 && b < 2000) {
            route_split(post, (uint32_t)b, 1);
            lone++;
        }
        if (a > 0 && b > 0) {
            ends[d] = (uint16_t)na;
            ends[(int16_t)back] = (uint16_t)nb;
            lone -= 2;
        }
    }
    ends[8] = (uint16_t)lone;
    for (int16_t d = 0; d < 4; d++) {
        uint16_t back = (uint16_t)(d - 4) & 7;
        if ((int16_t)ends[d] > 0 && (int16_t)ends[(int16_t)back] > 0) {
            uint8_t *ua = unit_ptr((int16_t)ends[d]), *ub = unit_ptr((int16_t)ends[(int16_t)back]);
            if (P(uint8_t, ub, 0x14) == P(uint8_t, ua, 0x14) && P(int16_t, ua, 0x42) && !(P(uint32_t, ua, 0x3e) >> 12 & 1) &&
                P(int16_t, ub, 0x42) && !(P(uint32_t, ub, 0x3e) >> 12 & 1)) {
                uint32_t a32, b32;
                memcpy(&a32, &ends[d], 4);
                memcpy(&b32, &ends[(int16_t)back], 4);
                wall_segment_build(a32, b32);
            }
        }
    }
    if (lone > 0 && !players_allied(P(uint8_t, unit_ptr((int32_t)(post & 0xffff)), 0x14), (uint16_t)I(uint32_t, 0x1b65)))
        recon_rescout();
}

/* 0x1007aa2b: like walls_connect, for posts being built: not when a wall already runs that
 * way (route kind 1); when they are too close, a post standing between them splits the old
 * segment instead (and nothing is connected). 1 if connected */
int32_t __cdecl walls_connect_new(uint32_t a, uint32_t b)
{
    uint8_t *ua = unit_ptr((int16_t)a), *ub = unit_ptr((int16_t)b);
    if (!ua || !ub || P(uint8_t, ub, 0x14) != P(uint8_t, ua, 0x14))
        return 0;
    if (!P(int16_t, ua, 0x42) || (P(uint32_t, ua, 0x3e) >> 12 & 1) || !P(int16_t, ub, 0x42) ||
        (P(uint32_t, ub, 0x3e) >> 12 & 1))
        return 0;
    int16_t dir = unit_direction(a, b);
    if (unit_route_kind1((int16_t)a, dir) == 1)
        return 0;
    if (posts_too_close(ua, ub) == 1) {
        int32_t ids[20];
        int16_t n = (int16_t)units_on_line(a, b, ids);
        for (int16_t k = 0; k < n; k++)
            if (unit_is_post((int16_t)ids[k]) == 1) {
                route_split(a, b, 1);
                break;
            }
        return 0;
    }
    if (wall_segment_build(a, b) >= 0)
        wall_crush_between(ua, ub);
    return 1;
}

/* 0x1007abf1: when the route record from `a` towards `b` is not of kind 2, the wall between
 * them is taken down (the record kept as kind 2). 1 if it was */
int32_t __cdecl wall_drop_unless_down(uint32_t a, uint32_t b)
{
    int16_t d = unit_direction(a, b);
    int32_t r = unit_route_kind2((int16_t)a, d);
    if (r != 1)
        route_split(a, b, 0);
    return r != 1;
}


/* 0x1007b759: whether a unit is of types 0x44-0x4f (posts that are not walls) */
int32_t __cdecl unit_is_tower(int16_t unit)
{
    uint8_t *u = unit_ptr(unit);
    return u && P(int32_t, u, 0xc) >= 0x44 && P(int32_t, u, 0xc) <= 0x4f;
}

/* 0x1007ba1b: stops beacon direction sprite `dir` (the second set of eight with `second`)
 * with message 0x10157324 */
void __cdecl beacon_arrow_stop(int16_t dir, int32_t second)
{
    if (second == 1)
        dir += 8;
    SpriteEmptyQueue(IP(void *, ISO_HSL), IP(void *, 0x32 + dir * 0xe));
    SpriteSendMessage(IP(void *, ISO_HSL), IP(void *, 0x32 + dir * 0xe), 1, (uint32_t *)ORIG_PTR(0x10157324));
}

/* 0x1007ba95: the unit in one of the cells beside (x, y), 1 and 3 directions either way from
 * `dir` (in that order), or -1 (0xffff). Only the low 16 bits count */
uint32_t __cdecl unit_beside(int32_t x, uint32_t y, int16_t dir)
{
    static const int16_t turn[4] = {1, 3, -3, -1};
    for (int k = 0; k < 4; k++) {
        uint16_t d = (uint16_t)(dir + turn[k]) & 7;
        int32_t nx = STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4)] + x;
        uint32_t ny = (uint32_t)(STEP[PTR32_OFF((y & 1) * 2 + (int16_t)d * 4 + 1)] + (int32_t)y);
        if (map_cell_valid(nx, (int32_t)ny) == 1 && CELL_ID(CELL(nx, ny)))
            return CELL_ID(CELL(nx, ny));
    }
    return 0xffff;
}

/* step one cell in direction d (both coordinates from the old row's parity) */
static void step_dir(int32_t *x, uint32_t *y, int16_t d)
{
    int32_t dx = STEP[PTR32_OFF(d * 4 + (*y & 1) * 2)], dy = STEP[PTR32_OFF(d * 4 + (*y & 1) * 2 + 1)];
    *x += dx;
    *y += (uint32_t)dy;
}

/* the cell (x, y) if it is on the map (visited), else 0 with *ok 0 */
static uint32_t cell_at(int32_t x, uint32_t y, int *ok)
{
    *ok = map_cell_valid(x, (int32_t)y) == 1;
    if (!*ok)
        return 0;
    line_visit(x, (int32_t)y);
    return CELL(x, y);
}

/* the post at the far end of the line from a post being placed in direction d, or 0 */
static uint16_t beacon_target(int32_t x0, uint32_t y0, int16_t d)
{
    int32_t x = STEP[PTR32_OFF((y0 & 1) * 2 + d * 4)] + x0;
    uint32_t y = (uint32_t)(STEP[PTR32_OFF((y0 & 1) * 2 + d * 4 + 1)] + (int32_t)y0);
    int16_t steps = 0;
    int ok;
    uint32_t c;
    if (!(d & 1)) {
        int16_t tower = 0;
        for (;; steps++) {
            if (steps > 0x13 || map_cell_valid(x, (int32_t)y) != 1)
                return 0;
            line_visit(x, (int32_t)y);
            c = CELL(x, y);
            if (c >> 14 & 1)
                return 0;
            uint16_t id = (uint16_t)CELL_ID(c);
            if (id && unit_is_post((int16_t)id) && steps > 0) {
                if (unit_is_wall((int16_t)id) == 1) {
                    if (!line_squeezed(x0, y0, x, y, d))
                        return id;
                } else {
                    uint8_t *u = unit_ptr(id);
                    int ux = P(int16_t, u, 0x52), uy = P(int16_t, u, 0x54), a, b;
                    int32_t cell = IsoVTilePos(g_iso, &ux, &uy, &a, &b);
                    if (I(int32_t, ISO_MAP_W) * (int32_t)y + x == cell) {
                        if (tower < 1 || id == tower)
                            return id;
                        return 0;
                    }
                }
            }
            if (c & 1)
                return 0;
            int16_t by = (int16_t)unit_beside(x, y, d);
            if (by >= 0) {
                if ((tower != 0 && tower != by) || unit_is_tower(by) != 1)
                    return 0;
                tower = by;
            }
            step_dir(&x, &y, d);
        }
    }
    for (;; steps++) {
        if (steps > 0x13 || map_cell_valid(x, (int32_t)y) != 1)
            return 0;
        line_visit(x, (int32_t)y);
        c = CELL(x, y);
        if (c >> 15 & 1) {
            /* a raised cell: the cell after it may hold a wall post, or a tower filling it
             * and the next one */
            step_dir(&x, &y, d);
            c = cell_at(x, y, &ok);
            if (ok && CELL_ID(c) && unit_is_post((int16_t)CELL_ID(c))) {
                uint16_t id = (uint16_t)CELL_ID(c);
                if (unit_is_wall((int16_t)id) == 1)
                    return id;
                step_dir(&x, &y, d);
                c = cell_at(x, y, &ok);
                if (ok && CELL_ID(c) && CELL_ID(c) == (uint32_t)(int32_t)(int16_t)id)
                    return (uint16_t)CELL_ID(c);
            }
            continue;
        }
        if (c >> 14 & 1)
            return 0;
        if (CELL_ID(c) && unit_is_post((int16_t)CELL_ID(c))) {
            uint16_t id = (uint16_t)CELL_ID(c);
            if (unit_is_wall((int16_t)id) == 1) {
                if (steps > 0)
                    return id;
            } else {
                int32_t tx = x;
                uint32_t ty = y;
                step_dir(&tx, &ty, d);
                uint32_t c2 = cell_at(tx, ty, &ok);
                if (ok && CELL_ID(c2) && CELL_ID(c2) == (uint32_t)(int32_t)(int16_t)id)
                    return (uint16_t)CELL_ID(c2);
                x = tx; /* the walk goes on from the cell after the tower */
                y = ty;
                if (ok)
                    c = c2;
            }
        }
        if (c & 1)
            return 0;
        step_dir(&x, &y, d);
    }
}

/* 0x1007af92: the beacon directions for a post `player` is placing at (x, y): in each of
 * the eight directions the line is followed up to 20 cells (see beacon_target). Where it
 * ends at a post of `player`, both ends show their arrow (0x1007b7b2); otherwise, for the
 * local player, the arrows of that direction stop. 1 */
int32_t __cdecl beacon_directions(int32_t x, uint32_t y, uint16_t player)
{
    int tx = x, ty = (int)y, sx, sy;
    IsoVTilePos(g_iso, &tx, &ty, &sx, &sy);
    for (int16_t d = 0; d < 8; d++) {
        int16_t c = (int16_t)beacon_target(tx, (uint32_t)ty, d);
        if (c < 1 || c > 1999) {
            if (I(int32_t, 0x1b65) == (int16_t)player) {
                beacon_arrow_stop(d, 0);
                beacon_arrow_stop((int16_t)((uint16_t)(d - 4) & 7), 1);
            }
        } else {
            uint8_t *u = unit_ptr(c);
            if (u && P(uint8_t, u, 0x14) == player) {
                beacon_arrow_show(sx, sy, d, 0);
                beacon_arrow_show(P(int16_t, u, 0x52), P(int16_t, u, 0x54), (int16_t)((uint16_t)(d - 4) & 7), 1);
            }
        }
    }
    return 1;
}

/* IsoHideBeaconDirections: hides the 16 beacon direction sprites (0x2e, 0xe bytes each) */
void __cdecl IsoHideBeaconDirections(uint8_t *iso)
{
    g_iso_SET(iso);
    for (int16_t k = 0; k < 0x10; k++)
        if (I(int32_t, 0x2e + k * 0xe) && IP(void *, 0x32 + k * 0xe)) {
            SpriteEmptyQueue(IP(void *, ISO_HSL), IP(void *, 0x32 + k * 0xe));
            SpriteHide(IP(void *, ISO_HSL), IP(void *, 0x32 + k * 0xe), 1);
        }
}

/* 0x1007c1d5: shows a wall piece's frame for its direction: still (cel dir*9+4), or with
 * 0x11c set, its looping animation (cels dir*10 to +9) */
void __cdecl wall_piece_frame(int16_t k)
{
    uint8_t *p = PIECES + k * 0xe;
    SpriteEmptyQueue(IP(void *, ISO_HSL), PP(void *, p, 6));
    uint32_t dir = P(uint32_t, p, 10) >> 9 & 7;
    if (!I(int32_t, 0x11c)) {
        SpriteShow(IP(void *, ISO_HSL), PP(void *, p, 6), dir * 9 + 4, 1);
    } else {
        SpriteSendMessage(IP(void *, ISO_HSL), PP(void *, p, 6), 1, MSG_STOP);
        MSG_ANIM[1] = dir * 10;
        MSG_ANIM[2] = MSG_ANIM[1] + 9;
        MSG_ANIM[3] = 0x53;
        SpritePostMessage(IP(void *, ISO_HSL), PP(void *, p, 6), 4, MSG_ANIM);
        SpritePostMessage(IP(void *, ISO_HSL), PP(void *, p, 6), 4, MSG_LOOP);
    }
}

/* 0x1007c35e: redraws every wall piece in use */
void __cdecl wall_pieces_refresh(void)
{
    for (int16_t k = 0; (int32_t)k < I(int32_t, 0xe11b); k++)
        if (P(uint8_t, PIECES, 10 + k * 0xe) & 1)
            wall_piece_frame(k);
}

/* loads the sprite copies of `res` into a table of `n` 0xe-byte records (resource at
 * `res_off`, sprite at +4 after it); `idle` stops their message processing */
static void load_sprites(uint8_t *base, int32_t n, uint32_t res, uint32_t err, int idle)
{
    for (int16_t k = 0; (int32_t)k < n; k++) {
        uint8_t *r = base + k * 0xe;
        if (P(uint32_t, r, 0))
            continue;
        P(uint32_t, r, 0) = RtCopy(IP(void *, ISO_APP), res);
        RtLoad(IP(void *, ISO_APP), P(uint32_t, r, 0));
        PP_SET(void *, r, 4, PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), P(uint32_t, r, 0)), 1));
        if (!P(uint32_t, r, 0) || !PP(void *, r, 4)) {
            str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(err), (int)k);
            plat_debug_print((const char *)(g_iso + 0xdea));
            I(int32_t, 0xa06) = 1;
        }
        if (idle)
            SpriteSetProcessMsgs(IP(void *, ISO_HSL), PP(void *, r, 4), 0);
        I(uint32_t, 0x1858) = P(uint32_t, r, 0);
    }
}

/* IsoInitEnergyWalls: makes 100 wall pieces (copies of `wall`) and 100 segment records, the
 * 16 beacon direction arrows, 8 "umbDiamond" and 128 "umbNop" sprites. Only with sprites
 * shown (not in the map editor) */
void __stdcall IsoInitEnergyWalls(uint8_t *iso, uint32_t wall, uint32_t arrow, uint32_t diamond, uint32_t nop)
{
    g_iso_SET(iso);
    if (!P(int32_t, iso, ISO_HAVE_SPRITES))
        return;
    I(int32_t, 0xe11b) = 100;
    SEG_N = 100;
    I(uint32_t, 0xd6c7) = wall;
    int32_t size = I(int32_t, 0xe11b) * 0xe;
    str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x10147404), size);
    plat_debug_print((const char *)(g_iso + 0xdea));
    PIECES_SET(winmalloc((SIZE_T)size, 1));
    if (!PIECES)
        return;
    load_sprites(PIECES + 2, I(int32_t, 0xe11b), wall, 0x10147430, 1);
    SEGS_SET(winmalloc((SIZE_T)(SEG_N * 0x86), 1));
    if (!SEGS)
        return;
    for (int32_t k = 0; k < SEG_N; k++)
        memset(SEGS + k * 0x86, 0, 0x86);
    load_sprites(g_iso + 0x2e, 0x10, arrow, 0x10147458, 0);
    load_sprites(g_iso + 0xcee8, 8, diamond, 0x10147484, 0);
    load_sprites(g_iso + 0xcf58, 0x80, nop, 0x101474ac, 1);
    G(uint32_t, 0x1017bafc) = diamond;
}

/* ---- 0x1007d144-0x1007d592 (part 83): a new post's walls ---- */

#define post_placed ((void(__cdecl *)(uint32_t))(void *)&post_tick)

/* 0x1007d228: connects post `post` to the posts its route records point at (ids 1-1999);
 * in network games each new wall is sent to the others */
void __cdecl post_connect_all(uint32_t post, int check)
{
    uint8_t *u = unit_ptr((int16_t)post);
    if (!P(int16_t, u, 0x42) || (P(uint32_t, u, 0x3e) >> 12 & 1))
        return;
    for (int16_t d = 0; d < 8; d++) {
        if (!unit_route_kind2((int16_t)post, d))
            continue;
        int16_t other = (int16_t)route_neighbour((int16_t)post, d);
        uint32_t o = (uint32_t)(int32_t)other;
        if ((int32_t)o > 0 && (int32_t)o < 2000 && walls_connect(post, o, 0, check) && I(int32_t, 0x175))
            net_send_wall((int16_t)post, other, 1);
    }
}

/* 0x1007d16c: when a post's walls are due (+0x3e bit 5): by its power state (0x10001f74),
 * connected (powered, or state -0x7ffe) or dropped (-0x7ffd); the flag is cleared */
void __cdecl post_update_walls(uint32_t post)
{
    if (!(P(uint32_t, unit_ptr(post & 0xffff), 0x3e) >> 5 & 1))
        return;
    int16_t state = (int16_t)power_check((int16_t)post);
    if (state == -0x7ffe || state == 1)
        post_connect_all(post, 1);
    else if (state == -0x7ffd)
        post_drop(post);
    P(uint32_t, unit_ptr(post & 0xffff), 0x3e) &= 0xffffffdf;
}

/* 0x1007d144: a post was placed */
void __cdecl post_new(uint32_t post)
{
    post_update_walls(post);
    post_placed(post);
}

/* 0x1007d323: a new post looks in each direction (from its second cell, up to 19 cells on
 * the map) for the first post, and builds a wall to it if it is the same player's, has walls
 * and is not too close */
void __cdecl post_find_walls(uint32_t post)
{
    uint8_t *u = unit_ptr(post & 0xffff);
    if (!P(int16_t, u, 0x42) || (P(uint32_t, u, 0x3e) >> 12 & 1))
        return;
    int x = P(int16_t, u, 0x52), tx, ty;
    uint32_t y = (uint32_t)(int32_t)P(int16_t, u, 0x54);
    IsoVTilePos(g_iso, &x, (int *)&y, &tx, &ty);
    for (int16_t d = 0; d < 8; d++) {
        uint32_t found = 0xffffffff;
        uint32_t cy = y + STEP[PTR32_OFF(d * 4 + (y & 1) * 2 + 1)];
        int32_t cx = x + STEP[PTR32_OFF(d * 4 + (y & 1) * 2)] + STEP[PTR32_OFF(d * 4 + (cy & 1) * 2)];
        cy += STEP[PTR32_OFF(d * 4 + (cy & 1) * 2 + 1)];
        for (int n = 2; n <= 0x13 && map_cell_valid(cx, (int32_t)cy) == 1; n++) {
            line_visit(cx, (int32_t)cy);
            uint32_t c = IP(uint32_t *, 0x1934)[(cy << (I(uint8_t, 0x1aa0) & 0x1f)) + cx];
            if ((c >> 16 & 0xfff) && unit_is_post((int16_t)((uint16_t)(c >> 16) & 0xfff))) {
                found = c >> 16 & 0xfff;
                break;
            }
            cx += STEP[PTR32_OFF(d * 4 + (cy & 1) * 2)];
            cy += STEP[PTR32_OFF(d * 4 + (cy & 1) * 2 + 1)];
        }
        uint8_t *o;
        if ((int32_t)found > 0 && (o = unit_ptr((int32_t)found)) && P(int16_t, o, 0x42) &&
            !(P(uint32_t, o, 0x3e) >> 12 & 1) && P(uint8_t, o, 0x14) == P(uint8_t, u, 0x14) && !posts_too_close(u, o))
            wall_segment_build(post, found);
    }
}

/* 0x1007a2e9: wall post `id` placed at cell (x, y) joins the posts it lines up with: in
 * each of the four axes (directions d and d+4; odd ones from the next cell unless the
 * unit is a wall piece, `unit_is_wall`) the posts found both ways (`wall_post_along`) that
 * a segment joins are split there (`route_split`, with the post's footprint lifted), and
 * new segments are built from it to each end of its own player. Not reached by a test. */
void __cdecl wall_cell_mark(uint32_t id, int32_t x, uint32_t y)
{
    line_visit(x, (int32_t)y);
    for (int16_t d = 0; d < 4; d++) {
        int16_t back = (int16_t)((d - 4) & 7);
        uint16_t a, b;
        if (!(d & 1) || unit_is_wall((int16_t)id)) {
            a = wall_post_along(x, y, d);
            b = wall_post_along(x, y, back);
        } else {
            a = wall_post_along(x + STEP[PTR32_OFF(d * 4 + (y & 1) * 2)], (uint32_t)((int32_t)y + STEP[PTR32_OFF(d * 4 + (y & 1) * 2 + 1)]), d);
            b = wall_post_along(x + STEP[PTR32_OFF(back * 4 + (y & 1) * 2)], (uint32_t)((int32_t)y + STEP[PTR32_OFF(back * 4 + (y & 1) * 2 + 1)]),
                                back);
        }
        if ((int16_t)a > 0 && (int16_t)b > 0 && wall_pair_linked((int16_t)a, (int16_t)b)) {
            IsoUpdateFootprintC(g_iso, id & 0xffff, 0, 0);
            route_split(a, b, 1);
            IsoUpdateFootprintC(g_iso, id & 0xffff, 1, 0);
            uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
            uint8_t *pb = IPA(uint8_t *, ISO_UNITS, (int16_t)b);
            if (P(uint8_t, IPA(uint8_t *, ISO_UNITS, (int16_t)a), 0x14) == P(uint8_t, u, 0x14))
                wall_segment_build(a, id);
            if (P(uint8_t, pb, 0x14) == P(uint8_t, u, 0x14))
                wall_segment_build(id, b);
        }
    }
}

/* 0x1007b7b2: a beacon's arrow `dir` (the sprite at +0x32 + dir * 0xe; with `alt` 1 the
 * set 8 further, placed without the 32/16 offset) beside the point (x, y) by the table
 * 0x1015b568/0x1015b570 (15 and 10 pixels a step), flipped for directions 0, 1 and 7, at
 * level 0x2774, told 0x10157334, then posted the animation 0x101572c0 (its speed by the
 * direction: 0 10, 1 15, 7 5, others (4 - (dir - 2)) * 5; the last frame 4 more, 0x53) and
 * 0x10157338. Not reached by a test. */
void __cdecl beacon_arrow_show(int32_t x, int32_t y, int16_t dir, int32_t alt)
{
    void *s = IP(void *, 0x32 + dir * 0xe);
    int32_t px = G(int8_t, 0x1015b568 + dir) * 0xf + x + 0x20, py = G(int8_t, 0x1015b570 + dir) * 10 + y + 0x10;
    if (alt == 1) {
        s = IP(void *, 0x32 + (dir + 8) * 0xe);
        px = G(int8_t, 0x1015b568 + dir) * 0xf + x;
        py = G(int8_t, 0x1015b570 + dir) * 10 + y;
    }
    void *hsl = IP(void *, ISO_HSL);
    SpriteEmptyQueue(hsl, s);
    SpriteSetPosition(hsl, s, px, py, 0);
    SpriteSetFlip(hsl, s, dir == 0 || dir == 1 || dir == 7, 0);
    SpriteSetLevel(hsl, s, 0x2774);
    SpriteSendMessage(hsl, s, 1, (const uint32_t *)ORIG_PTR(0x10157334));
    int32_t speed = dir == 0 ? 10 : dir == 1 ? 0xf : dir == 7 ? 5 : (4 - (dir - 2)) * 5;
    G(int32_t, 0x101572c4) = speed;
    G(int32_t, 0x101572c8) = speed + 4;
    G(int32_t, 0x101572cc) = 0x53;
    SpritePostMessage(hsl, s, 4, (const uint32_t *)ORIG_PTR(0x101572c0));
    SpritePostMessage(hsl, s, 4, (const uint32_t *)ORIG_PTR(0x10157338));
}

/* 0x1007ae8f: posts `a` and `b` of one player, both powered (+0x42) and without a virus
 * (+0x3e bit 12), not too close: a segment is built between them, and whatever stands in
 * it is crushed. Not reached by a test. */
void __cdecl wall_segment_rebuild(uint32_t a, uint32_t b)
{
    uint8_t *ua = IPA(uint8_t *, ISO_UNITS, (int16_t)a), *ub = IPA(uint8_t *, ISO_UNITS, (int16_t)b);
    if (!ua || !ub || P(uint8_t, ub, 0x14) != P(uint8_t, ua, 0x14) || !P(int16_t, ua, 0x42) ||
        (P(uint32_t, ua, 0x3e) >> 12 & 1) || !P(int16_t, ub, 0x42) || (P(uint32_t, ub, 0x3e) >> 12 & 1) ||
        posts_too_close(ua, ub) == 1)
        return;
    if (wall_segment_build(a, b) >= 0)
        wall_crush_between(ua, ub);
}

/* 0x1007ac5d: every segment (in use, between posts 1-1999) whose post is gone is cleared
 * (and the remaining post's link +0x372 in its direction, or the opposite one for the
 * second post, emptied); the others are built again (`wall_segment_rebuild`). Not reached
 * by a test. */
void __cdecl wall_segments_refresh(void)
{
    for (int32_t i = 0; i < SEG_N; i++) {
        uint8_t *g = SEGS + i * 0x86;
        if (!P(int32_t, g, 0))
            continue;
        int16_t a = P(int16_t, g, 4), b = P(int16_t, g, 6);
        if (a <= 0 || a >= 2000 || b <= 0 || b >= 2000)
            continue;
        uint8_t *ua = IPA(uint8_t *, ISO_UNITS, a), *ub = IPA(uint8_t *, ISO_UNITS, b);
        if (!ua || !ub) {
            P(int32_t, g, 0) = 0;
            P(int16_t, g, 4) = 0;
            P(int16_t, g, 6) = 0;
            P(int32_t, g, 10) = 0;
            int16_t d = P(int16_t, g, 8);
            if (ua)
                P(int16_t, ua, 0x372 + d * 2) = -1;
            if (ub)
                P(int16_t, ub, 0x372 + (int16_t)((d - 4) & 7) * 2) = -1;
        } else {
            wall_segment_rebuild(((uint32_t)(uintptr_t)ua & 0xffff0000) | P(uint16_t, ua, 0x1cb),
                                 ((uint32_t)(uintptr_t)ub & 0xffff0000) | P(uint16_t, ub, 0x1cb));
        }
    }
}

/* 0x10078d58: the player owning the wall post next to cell (x, y), 0 for none. Not
 * reached by a test. */
uint32_t __cdecl cell_wall_owner(int32_t x, uint32_t y)
{
    int16_t dir[4];
    line_visit(x, (int32_t)y);
    int16_t post = (int16_t)wall_post_near(x, y, dir);
    if (post < 1 || post > 1999)
        return 0;
    return P(uint8_t, IPA(uint8_t *, ISO_UNITS, post), 0x14);
}

/* 0x1007a27b: the segment between posts `a` and `b` goes (`route_split`, removing) and
 * `a`'s player hears 0x27: 1. Not reached by a test. */
int32_t __cdecl wall_unlink(uint32_t a, uint32_t b)
{
    route_split(a, b, 1);
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, a & 0xffff);
    if (u)
        player_announce(P(uint8_t, u, 0x14), 0x27, 1);
    return 1;
}

/* 0x1007a562: whether posts `a` and `b` are linked: `b` is `a`'s neighbour in its
 * direction, or a segment joins them. Not reached by a test. */
int32_t __cdecl wall_linked(uint32_t a, uint32_t b)
{
    int16_t dir = unit_direction(a, b);
    if ((int32_t)(int16_t)route_neighbour((int16_t)a, dir) == (int32_t)(b & 0xffff))
        return 1;
    return (int16_t)segment_find((int16_t)a, (int16_t)b) >= 0;
}

/* the segments from post `id` to each neighbour along the four axes split (`remove`:
 * whether the segment goes) */
static void post_split_all(uint32_t id, int32_t remove)
{
    for (int16_t d = 0; d < 4; d++) {
        int32_t n = (int16_t)route_neighbour((int16_t)id, d);
        if (n > 0 && n < 2000)
            route_split(id, (uint32_t)n, remove);
        n = (int16_t)route_neighbour((int16_t)id, (int16_t)((d - 4) & 7));
        if (n > 0 && n < 2000)
            route_split(id, (uint32_t)n, remove);
    }
}

/* 0x1007a8ab: a post is dropped: its segments split, kept. Not reached by a test. */
void __cdecl post_drop(uint32_t id) { post_split_all(id, 0); }

/* 0x1007a96b: a post changed owner: its segments go. Not reached by a test. */
void __cdecl wall_owner_changed(uint32_t id) { post_split_all(id, 1); }

/* a sprite and its resource (+0 resource, +4 sprite) go */
static void sprite_res_free(uint8_t *e)
{
    SpriteEmptyQueue(IP(void *, ISO_HSL), PP(void *, e, 4));
    SpriteHide(IP(void *, ISO_HSL), PP(void *, e, 4), 1);
    RtDelete(IP(void *, ISO_APP), P(uint32_t, e, 0));
    P(uint32_t, e, 0) = 0;
    PP_SET(void *, e, 4, 0);
}

/* 0x1007cbde: the end of a map: the wall pieces (+0x1b13, +0xe11b of them) and their list,
 * the segments (+0xe123), the beacon arrows (16 at +0x2e), and the sprites at +0xcee8 (8)
 * and +0xcf58 (0x80) go. With +0x154 the first used one of each player's 0x80 entries at
 * +0x1bab (sprite +0x1bb7) goes too (only the first: the original's loop stops there). Not
 * reached by a test. */
void __cdecl walls_free_all(void)
{
    if (IP(uint8_t *, 0x1b13)) {
        for (int16_t i = 0; i < I(int32_t, 0xe11b); i++)
            if (P(uint32_t, IP(uint8_t *, 0x1b13), 2 + i * 0xe))
                sprite_res_free(IP(uint8_t *, 0x1b13) + 2 + i * 0xe);
        winfree(IP(uint8_t *, 0x1b13));
        IP_SET(uint8_t *, 0x1b13, 0);
    }
    if (IP(uint8_t *, 0xe123)) {
        winfree(IP(uint8_t *, 0xe123));
        IP_SET(uint8_t *, 0xe123, 0);
    }
    for (int i = 0; i < 0x10; i++)
        if (I(uint32_t, 0x2e + i * 0xe))
            sprite_res_free(g_iso + 0x2e + i * 0xe);
    for (int i = 0; i < 8; i++)
        if (I(uint32_t, 0xcee8 + i * 0xe))
            sprite_res_free(g_iso + 0xcee8 + i * 0xe);
    for (int i = 0; i < 0x80; i++)
        if (I(uint32_t, 0xcf58 + i * 0xe))
            sprite_res_free(g_iso + 0xcf58 + i * 0xe);
    for (int p = 0; p < 8; p++)
        for (int i = 0; i < 0x80; i++) {
            uint8_t *e = g_iso + p * ISO_PLAYER_SIZE + i * 0x14;
            if (P(int16_t, e, 0x1bab)) {
                if (I(int32_t, 0x154))
                    sprite_res_free(e + 0x1bb7);
                break;
            }
        }
}
