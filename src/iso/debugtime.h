/* Game logic: debug output (switched off) and AI timing (debugtime.c) */
#ifndef DOMINION_ISO_DEBUGTIME_H
#define DOMINION_ISO_DEBUGTIME_H

#include <stdint.h>

int32_t __cdecl iso_debug_print(); /* compiled out in the original; callers pass anything */
int32_t __cdecl iso_debug_log(); /* compiled out in the original; callers pass anything */
int32_t __cdecl IsoDebugFile(void);
void __cdecl ai_timing_start(void);
void __cdecl ai_timing_log(int level, const char *what, uint32_t since);

void __cdecl IsoOpenDebugFilesC(void);
void __cdecl IsoCloseDebugFilesC(void);

#endif
