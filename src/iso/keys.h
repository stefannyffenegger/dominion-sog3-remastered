/* Ours (Phase 2): rebindable keys, [Keys] in Dominion.ini (keys.c) */
#ifndef DOMINION_ISO_KEYS_H
#define DOMINION_ISO_KEYS_H

#include <stdint.h>

#define KEYS_SHIFT 1
#define KEYS_CTRL 2
#define KEYS_ALT 4

/* a key pressed (`down`) or let go, with the modifiers `mods` (KEYS_*) held: 0 as it is,
 * 1 the game gets *vk with the modifiers *out_mods instead, -1 the game doesn't get it */
int keys_translate(int down, uint32_t mods, uint32_t *vk, uint32_t *out_mods);
/* (polled keys: the arrows and the keys above them scroll) the game's key `vk` is held: it
 * itself, unless it does something else now, or a key that does what it did */
int keys_held(uint32_t vk);

#endif
