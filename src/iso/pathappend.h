/* Game logic: adding a list of path nodes to a unit's path (pathappend.c) */
#ifndef DOMINION_ISO_PATHAPPEND_H
#define DOMINION_ISO_PATHAPPEND_H

#include <stdint.h>

int32_t __cdecl path_append(uint32_t id, int32_t list);
int32_t __cdecl path_after(uint32_t id, int32_t at, int32_t k);
int32_t __cdecl path_put_after(uint32_t id, int32_t at, int32_t list);

#endif
