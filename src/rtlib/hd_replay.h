/* (ours) the HD renderer's replay of the sprite merges (hd_replay.c): 1 when drawn into the
 * destination's twin, 0 when it has none or the source can't be doubled */
#ifndef DOMINION_RTLIB_HD_REPLAY_H
#define DOMINION_RTLIB_HD_REPLAY_H

#include <stdint.h>
#include "blit.h"

int hd_replay_merge(uint32_t dst, uint32_t src, int w, int h, int dx, int dy, int sx, int sy, uint32_t flip,
                    uint32_t cmap, const MergeEnv *e);
int hd_replay_fx_merge(uint32_t dst, uint32_t src, int w, int h, int dx, int dy, int sx, int sy, uint32_t flip,
                       uint32_t fx, uint32_t arg, uint32_t cmap, const FxEnv *e);
/* a tile (tileblit.h) drawn into dst by tile_draw's blitter: with packs, begin is called
 * before the blit and hd_replay_tile after it with what the blitter was given; the twin
 * takes what changed and the pack's replacement goes into its colour layer */
void hd_replay_tile_begin(uint32_t dst, uint32_t tile, int x, int y, uint32_t cx, uint32_t cy);
void hd_replay_tile(uint32_t dst, uint32_t tile, uint32_t w, uint32_t h, int x, int y, uint32_t cx, uint32_t cy);
/* the shroud's fill of a whole tile (tile_fill), the same way: begin first, with any tile */
void hd_replay_tile_fill(uint32_t dst, int x, int y);

#endif
