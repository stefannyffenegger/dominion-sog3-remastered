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

#endif
