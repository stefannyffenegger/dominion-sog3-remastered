/* A map file's full path, and which clock a match runs on (mappath.c) */
#ifndef DOMINION_ISO_MAPPATH_H
#define DOMINION_ISO_MAPPATH_H

#include <stdint.h>

void __cdecl map_path(const char *name, char *out, int as_is);
uint32_t __cdecl match_clock(void);

#endif
