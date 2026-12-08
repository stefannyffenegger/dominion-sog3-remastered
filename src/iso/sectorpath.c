/* The game logic, 0x1008deb1-0x1008eff5: finding a path across map sectors. Each end of the
 * path (the start at 0x1017c7a0, the destination at 0x1017c7f8: x, y, its sector, the
 * number of links, then up to 20 links of sector and distance) is joined to the sector
 * graph: a point in an area (cell value below 0x80) becomes a new node linked to each of
 * the area's sectors, a point on a sector (0x80-0xfd) is that sector. Then an A* search runs
 * from the destination towards the start (estimate: the x plus y distance), with its nodes
 * from a pool of 100, and the chain of parents gives the path from the start. The float
 * math follows the original's x87 code. */
#include "iso_core.h"
#include "vecscore.h"
#include "aim.h"
#include "pathtable.h"
#include "sectorpath.h"
#include "crt.h"

/* not rewritten yet (names ours, provisional) */

#define FROM ((int16_t *)ORIG_PTR(0x1017c7a0)) /* x, y, sector, links, then sector/distance pairs */
#define TO ((int16_t *)ORIG_PTR(0x1017c7f8))
#define POOL GP(PathNode *, 0x1014946c)
#define FREE GP(PathNode *, 0x10149470)
#define FREE_SET(v_) GP_SET(PathNode *, 0x10149470, v_)
#define FREE_COUNT G(int32_t, 0x10149474)
#define OPEN GP(PathNode *, 0x10149478)   /* list heads (dummy nodes) */
#define OPEN_SET(v_) GP_SET(PathNode *, 0x10149478, v_)
#define CLOSED GP(PathNode *, 0x1014947c)
#define CLOSED_SET(v_) GP_SET(PathNode *, 0x1014947c, v_)
#define OPEN_COUNT G(int32_t, 0x10149480)
#define CLOSED_COUNT G(int32_t, 0x10149484)
#define CURRENT GP(PathNode *, 0x10149488)
#define CURRENT_SET(v_) GP_SET(PathNode *, 0x10149488, v_)

static int32_t ftol(long double v) { return (int32_t)(int64_t)v; }

/* the squared distance from (x, y) to sector s's point, with the original's int wrap */
static int32_t dist2(int32_t x, int32_t y, const uint8_t *s)
{
    uint32_t dy = (uint32_t)(y - P(int16_t, s, 0x16)), dx = (uint32_t)(x - P(int16_t, s, 0x14));
    return (int32_t)(dy * dy + dx * dx);
}

/* joins an end (FROM or TO) at map cell value `cell` to the sector graph; an area point
 * takes the next new node number from *virt */
static void end_links(int16_t *e, int32_t cell, int32_t *virt)
{
    int32_t n = 0;
    if (cell < 0x80) {
        uint8_t *area = path_area(cell);
        for (int k = 0; k < 20; k++) {
            if (P(int16_t, area, 2 + k * 2) < 0)
                continue;
            e[4 + n * 2] = P(int16_t, area, 2 + k * 2);
            uint8_t *s = path_sector(e[4 + n * 2]);
            e[5 + n * 2] = (int16_t)ftol(crt_sqrt((double)dist2(e[0], e[1], s)));
            if (e[5 + n * 2] > 0)
                n++;
        }
        e[3] = (int16_t)n;
        e[2] = (int16_t)*virt;
        (*virt)++;
    } else if (cell < 0xfe) {
        int16_t sec = (int16_t)(cell - 0x80);
        uint8_t *s = path_sector(sec);
        for (int k = 0; k < 20; k++) {
            if (P(int16_t, s, 0x1a + k * 4) < 0)
                continue;
            e[4 + n * 2] = P(int16_t, s, 0x1a + k * 4);
            e[5 + n * 2] = P(int16_t, s, 0x1c + k * 4);
            n++;
        }
        e[3] = (int16_t)n;
        e[2] = sec;
    }
}

/* the end's map cell value; off the sector map, the nearest point towards the other end
 * (which moves the end); 0xff: none */
static int32_t end_cell(int16_t *e, const int16_t *other)
{
    int32_t cell = (int32_t)path_cell_at(e[0], (uint32_t)(int32_t)e[1]);
    if (cell == 0xff) {
        int32_t x = e[0], y = e[1];
        cell = (int32_t)spath_nearest_cell(other[0], other[1], &x, &y);
        if (cell == 0xff)
            return 0xff;
        e[0] = (int16_t)x;
        e[1] = (int16_t)y;
    }
    return cell;
}

/* a one-point path to (x, y) */
static int32_t one_point(uint8_t *path, int16_t x, int16_t y)
{
    P(int32_t, path, 0) = 1;
    P(int16_t, path, 0x68) = x;
    P(int16_t, path, 0x6a) = y;
    return 1;
}

/* 0x1008deb1: a path from (x1, y1) to (x2, y2) across sectors into `path` (+0 the number of
 * points, +4 + k*2 the sector of point k, +0x68 + k*4 point k as x, y); the number of
 * points, 0 for none */
int32_t __cdecl sector_path_find(int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint8_t *path)
{
    TO[0] = (int16_t)x2;
    TO[1] = (int16_t)y2;
    FROM[0] = (int16_t)x1;
    FROM[1] = (int16_t)y1;
    for (int k = 0; k < 20; k++) {
        TO[3] = 0;
        TO[4 + k * 2] = -1;
        TO[5 + k * 2] = -1;
        FROM[3] = 0;
        FROM[4 + k * 2] = -1;
        FROM[5 + k * 2] = -1;
    }
    int32_t virt = path_sector_count();
    int32_t to_cell = end_cell(TO, FROM);
    if (to_cell == 0xff)
        return 0;
    end_links(TO, to_cell, &virt);
    int32_t from_cell = end_cell(FROM, TO);
    if (from_cell == 0xff)
        return 0;
    end_links(FROM, from_cell, &virt);
    if (from_cell == to_cell)
        return one_point(path, (int16_t)x2, (int16_t)y2);
    for (int k = 0; k < TO[3]; k++)
        if (TO[4 + k * 2] == FROM[2])
            return one_point(path, TO[0], TO[1]);
    for (int k = 0; k < FROM[3]; k++)
        if (FROM[4 + k * 2] == TO[2])
            return one_point(path, TO[0], TO[1]);
    PathNode *n = spath_search();
    if (!n)
        return 0;
    int32_t count = 0;
    for (; n; n = PN(n->parent), count++) {
        P(int16_t, path, 4 + count * 2) = (int16_t)n->sector;
        P(int16_t, path, 0x68 + count * 4) = (int16_t)n->x;
        P(int16_t, path, 0x6a + count * 4) = (int16_t)n->y;
    }
    P(int32_t, path, 0) = count;
    return count;
}

/* 0x1008e58e: the A* search from the destination; the node next to the start, 0 for none */
PathNode *__cdecl spath_search(void)
{
    spath_pool_reset();
    OPEN_SET(spath_pool_take());
    OPEN->parent = OPEN->prev = OPEN->next = 0;
    CLOSED_SET(spath_pool_take());
    CLOSED->parent = CLOSED->prev = CLOSED->next = 0;
    PathNode *s = spath_pool_take();
    s->x = TO[0];
    s->y = TO[1];
    s->sector = TO[2];
    s->g = 0;
    s->h = (float)spath_estimate(s);
    s->f = (float)((long double)s->g + s->h);
    s->parent = s->prev = s->next = 0;
    spath_open_insert(s);
    while (OPEN->next) {
        CURRENT_SET(spath_open_pop());
        if (spath_at_goal(CURRENT) == 1) {
            spath_closed_push(CURRENT);
            return CURRENT;
        }
        const int16_t *links = TO[2] == CURRENT->sector ? TO + 4 : (const int16_t *)(path_sector(CURRENT->sector) + 0x1a);
        for (int k = 0; k < 20; k++)
            if (links[k * 2] >= 0)
                spath_expand(links + k * 2);
        spath_closed_push(CURRENT);
    }
    return 0;
}

/* 0x1008e771: all 100 pool nodes free, both lists empty */
void __cdecl spath_pool_reset(void)
{
    FREE_SET(POOL);
    PathNode *last = POOL;
    for (int k = 1; k < 100; k++) {
        PathNode *n = (PathNode *)((uint8_t *)FREE + k * 0x28);
        n->pool = 0;
        last->pool = PTR32_INIT(n);
        last = n;
    }
    FREE_COUNT = 100;
    OPEN_COUNT = 0;
    CLOSED_COUNT = 0;
}

/* 0x1008e7fd: a node from the pool (unchecked) */
PathNode *__cdecl spath_pool_take(void)
{
    PathNode *n = FREE;
    FREE_SET(PN(n->pool));
    FREE_COUNT--;
    return n;
}

/* 0x1008e82e: the estimate from the node to the start (x plus y distance) */
long double __cdecl spath_estimate(const PathNode *n)
{
    int32_t dx = n->x - FROM[0];
    int32_t dy = n->y - FROM[1];
    int32_t sum = crt_abs(dy);
    return (long double)(int32_t)((uint32_t)sum + (uint32_t)crt_abs(dx));
}

/* 0x1008e887: the open node with the lowest estimate, taken off the list */
PathNode *__cdecl spath_open_pop(void)
{
    PathNode *n = PN(OPEN->next);
    OPEN->next = n->next;
    if (n->next)
        PN(n->next)->prev = PTR32_INIT(OPEN);
    OPEN_COUNT--;
    return n;
}

/* 0x1008e8d8: puts the node in the open list, sorted by estimate (after equal ones) */
void __cdecl spath_open_insert(PathNode *n)
{
    float f = n->f;
    PathNode *before = OPEN, *at = PN(OPEN->next);
    while (at && !(at->f >= f)) {
        before = at;
        at = PN(at->next);
    }
    before->next = PTR32_INIT(n);
    n->prev = PTR32_INIT(before);
    n->next = PTR32_INIT(at);
    if (at)
        at->prev = PTR32_INIT(n);
    OPEN_COUNT++;
    /* the original then walks the list without effect */
}

/* 0x1008e9a7: puts the node at the front of the closed list */
void __cdecl spath_closed_push(PathNode *n)
{
    PathNode *head = CLOSED, *first = PN(CLOSED->next);
    head->next = PTR32_INIT(n);
    n->prev = PTR32_INIT(head);
    n->next = PTR32_INIT(first);
    if (first)
        first->prev = PTR32_INIT(n);
    CLOSED_COUNT++;
}

/* 0x1008ea01: the link (sector, distance) from the current node: a new node, a better way
 * to an open one, or a closed one opened again when the way is shorter; 0 if not better */
int32_t __cdecl spath_expand(const int16_t *link)
{
    int16_t sec = link[0];
    uint8_t *s = path_sector(sec);
    int32_t pt[2] = {P(int16_t, s, 0x14), P(int16_t, s, 0x16)};
    float g = (float)((long double)link[1] + CURRENT->g);
    int32_t dx = pt[0] - FROM[0], dy = pt[1] - FROM[1];
    int32_t est = (int32_t)((uint32_t)crt_abs(dx) + (uint32_t)crt_abs(dy));
    float h = (float)est;
    float f = (float)((long double)est + g);
    PathNode *n = spath_open_find(pt);
    if (n) {
        if (!(n->g > g))
            return 0;
        spath_open_remove(n);
        n->g = g;
        n->h = h;
        n->f = f;
        n->parent = PTR32_INIT(CURRENT);
        spath_open_insert(n);
        return 1;
    }
    n = spath_closed_find(pt);
    if (n) {
        if (!(n->g > g))
            return 0;
        spath_closed_remove(n);
    } else {
        n = spath_pool_take();
    }
    n->parent = PTR32_INIT(CURRENT);
    n->x = pt[0];
    n->y = pt[1];
    n->sector = *link;
    n->g = g;
    n->h = (float)spath_estimate(n);
    n->f = (float)((long double)n->g + n->h);
    n->prev = n->next = 0;
    spath_open_insert(n);
    return 1;
}

static PathNode *find_in(PathNode *head, const int32_t *pt)
{
    for (PathNode *n = PN(head->next); n; n = PN(n->next))
        if (n->x == pt[0] && pt[1] == n->y)
            return n;
    return 0;
}

static void remove_from(PathNode *n)
{
    PathNode *before = PN(n->prev), *after = PN(n->next);
    before->next = PTR32_INIT(after);
    if (after)
        after->prev = PTR32_INIT(before);
    n->parent = n->prev = n->next = 0;
}

/* 0x1008ec79: the open node at point pt */
PathNode *__cdecl spath_open_find(const int32_t *pt) { return find_in(OPEN, pt); }

/* 0x1008ecdc: takes the node off the open list */
void __cdecl spath_open_remove(PathNode *n)
{
    remove_from(n);
    OPEN_COUNT--;
}

/* 0x1008ed61: the closed node at point pt */
PathNode *__cdecl spath_closed_find(const int32_t *pt) { return find_in(CLOSED, pt); }

/* 0x1008edc4: takes the node off the closed list */
void __cdecl spath_closed_remove(PathNode *n)
{
    remove_from(n);
    CLOSED_COUNT--;
}

/* 0x1008ee49: whether the node's sector is linked to the start */
int32_t __cdecl spath_at_goal(const PathNode *n)
{
    for (int k = 0; k < FROM[3]; k++)
        if (FROM[4 + k * 2] == n->sector)
            return 1;
    return 0;
}

/* 0x1008eea3: the first point on the sector map going from (x, y) towards (fx, fy), in steps
 * of 32 and then 0x1011318c (the last one landing on (fx, fy) when near); its cell value
 * (and the point in x, y), 0xff for none */
uint32_t __cdecl spath_nearest_cell(int32_t fx, int32_t fy, int32_t *x, int32_t *y)
{
    float p[2] = {(float)*x, (float)*y};
    float o[2] = {(float)fx, (float)fy};
    float dir[2];
    vec_direction(p, o, dir);
    long double dy = (long double)p[1] - o[1], dx = (long double)p[0] - o[0];
    float d = (float)crt_sqrt((double)(dy * dy + dx * dx));
    float step = 32.0f;
    for (;;) {
        if (step > d)
            return 0xff;
        int32_t cx = ftol((long double)dir[0] * step + p[0]);
        int32_t cy = ftol((long double)dir[1] * step + p[1]);
        uint32_t cell = path_cell_at(cx, (uint32_t)cy);
        if (cell != 0xff) {
            *x = cx;
            *y = cy;
            return cell;
        }
        long double next = (long double)step + G(float, 0x1011318c);
        step = (float)next;
        if (next > d && !(aim_fabs((float)((long double)d - step)) >= G(float, 0x1011318c)))
            step = d;
    }
}
