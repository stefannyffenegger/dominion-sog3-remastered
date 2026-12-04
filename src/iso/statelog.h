/* Test aid: per-tick hashes of the units' state (statelog.c) */
#ifndef DOMINION_ISO_STATELOG_H
#define DOMINION_ISO_STATELOG_H

void statelog_install(void);
void statelog_frame(void); /* at the start of every displayed frame */
#include <stdint.h>
extern void(__stdcall *statelog_tick)(uint8_t *iso); /* set when the log is on */


/* the test shell's part (hooks.c; nothing in ISO.R32, native.c): the original's own code is
 * patched to call the tick through `stub`, and to read the virtual clock */
void statelog_shell_tick(void(__stdcall *stub)(uint8_t *iso));
void statelog_shell_clock(uint32_t (*virtual_time)(void));

#endif
