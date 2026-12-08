/* Game logic: finding a path across map sectors (sectorpath.c) */
#ifndef DOMINION_ISO_SECTORPATH_H
#define DOMINION_ISO_SECTORPATH_H

#include <stdint.h>
#include "ptr32.h"

/* a search node (0x28 bytes, from a pool of 100) */
typedef struct PathNode {
    float f, g, h;            /* estimated total, cost so far, estimate to go */
    int32_t x, y, sector;     /* the sector's point and number */
    PTR32_T(struct PathNode *) parent; /* +0x18 (PN(n->parent) reads one) */
    PTR32_T(struct PathNode *) prev;   /* +0x1c: in the open or closed list */
    PTR32_T(struct PathNode *) next;   /* +0x20 */
    PTR32_T(struct PathNode *) pool;   /* +0x24: next free node */
} PathNode;
_Static_assert(sizeof(PathNode) == 0x28, "PathNode");
#define PN(field) PTR32_GET(PathNode *, field)

int32_t __cdecl sector_path_find(int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint8_t *path);
PathNode *__cdecl spath_search(void);
void __cdecl spath_pool_reset(void);
PathNode *__cdecl spath_pool_take(void);
long double __cdecl spath_estimate(const PathNode *n);
PathNode *__cdecl spath_open_pop(void);
void __cdecl spath_open_insert(PathNode *n);
void __cdecl spath_closed_push(PathNode *n);
int32_t __cdecl spath_expand(const int16_t *link);
PathNode *__cdecl spath_open_find(const int32_t *pt);
void __cdecl spath_open_remove(PathNode *n);
PathNode *__cdecl spath_closed_find(const int32_t *pt);
void __cdecl spath_closed_remove(PathNode *n);
int32_t __cdecl spath_at_goal(const PathNode *n);
uint32_t __cdecl spath_nearest_cell(int32_t fx, int32_t fy, int32_t *x, int32_t *y);

#endif
