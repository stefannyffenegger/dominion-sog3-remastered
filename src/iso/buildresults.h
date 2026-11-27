/* Game logic: the build results text, the ally test, a progress bar's fill (buildresults.c) */
#ifndef DOMINION_ISO_BUILDRESULTS_H
#define DOMINION_ISO_BUILDRESULTS_H

#include <stdint.h>

int __cdecl IsoGetUnitStringAndBuildResults(void *iso, int32_t type, uint32_t var, int32_t player);
int __cdecl IsoIsAllied(void *iso);
void __cdecl IsoFillProgressBar(void *iso, uint32_t res, int32_t frame, int32_t part, int32_t whole);

#endif
