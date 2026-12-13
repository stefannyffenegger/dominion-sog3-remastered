/* Ours (Phase 2): network games resumed from a saved game (netresume.c) */
#ifndef DOMINION_ISO_NETRESUME_H
#define DOMINION_ISO_NETRESUME_H

#include <stdint.h>

#define RESUME_MARK 0xfe     /* the start message's unit count: the match resumes a save */

int32_t __cdecl netsave_write(void);
int32_t __cdecl netsave_read(const uint8_t *chunk);
void __cdecl netsave_after_state(void);
void __cdecl netresume_list(void);
void __cdecl netresume_title(int32_t index, char *name, char *title);
void __cdecl netresume_choose(uint32_t to, int32_t index);
const char *__cdecl netresume_scenario(const char *file);
int __cdecl netresume_send(void);
int __cdecl netresume_load(void);

#endif
