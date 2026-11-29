/* Game logic: times and numbers as text (textfmt.c) */
#ifndef DOMINION_ISO_TEXTFMT_H
#define DOMINION_ISO_TEXTFMT_H

#include <stdint.h>

void __cdecl time_split(uint32_t ms, uint32_t *h, uint32_t *m, uint32_t *s);
void __cdecl IsoGetElapsedTimeStringC(uint8_t *iso, uint32_t var, int32_t seconds);
void __cdecl IsoFormatCommaNumberStringC(uint8_t *iso, uint32_t var, int32_t n);

#endif
