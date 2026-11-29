/* Game logic: a message in the middle of the screen (centretext.c) */
#ifndef DOMINION_ISO_CENTRETEXT_H
#define DOMINION_ISO_CENTRETEXT_H

#include <stdint.h>

void __cdecl show_text(const char *text, int32_t timed);
void __cdecl hide_text(void);

#endif
