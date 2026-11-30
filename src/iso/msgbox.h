/* Game logic: message boxes, the CD check's timers, preloading (msgbox.c) */
#ifndef DOMINION_ISO_MSGBOX_H
#define DOMINION_ISO_MSGBOX_H

#include <stdint.h>

int32_t __cdecl message_box(int32_t unused, const char *text, const char *title, uint32_t flags);
void __cdecl escape_backslashes(char *s);
int32_t __cdecl IsoCheckForCDC(uint8_t *iso, int32_t net, int32_t side, int32_t handler, int32_t unused);
void __cdecl cd_check_later(uint32_t unused, int32_t side, int32_t net);
int32_t __cdecl cd_check_schedule(uint32_t a);
int32_t __cdecl IsoPreloadUnitsC(uint8_t *iso);
int32_t __cdecl WEPC(void);

#endif
