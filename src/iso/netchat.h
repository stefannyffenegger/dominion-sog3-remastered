/* Game logic: chat messages (netchat.c) */
#ifndef DOMINION_ISO_NETCHAT_H
#define DOMINION_ISO_NETCHAT_H

#include <stdint.h>

uint32_t __cdecl net_chat_send(uint32_t to, const char *text, int32_t named);
uint32_t __cdecl net_chat_add(uint8_t *iso, int32_t from, const uint8_t *m);

#endif
