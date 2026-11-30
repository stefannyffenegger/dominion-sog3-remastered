/* The game logic, 0x10073750-0x10073acc: the developers' test drone, a unit of a chosen
 * kind (+0x106b) placed at (+0x106f, +0x1073) for player 0 that drives one of eight fixed
 * paths (0x10146aa8, point counts at 0x10146a88; points of x, y as ints and a byte). The
 * drone's id is kept in +0x1856. Not reached by a test. */
#include <string.h>
#include "iso_core.h"
#include "engineexp.h"
#include "unitdelete.h"
#include "status.h"
#include "debugmarks.h"
#include "pathnodes.h"
#include "pathlink.h"
#include "unitfollow.h"
#include "unitorder.h"
#include "drone.h"

#define NODE(k) (I(uint8_t *, 0x1984) + (k) * 0x12)
#define g_strcpy ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c70)

/* 0x10073750 (exported): a drone on path 1-8 ("invalid drone path" otherwise), when its
 * kind may be built (+0x78 of its row in table 0x197c); "Drone build failed" when no unit
 * could be made. Its path's points become a chain of vectors (+8 counted, +4/+6 the point,
 * +9 the byte, +0xa bit 8; "NO NEW VECTORS" in +0xdea when none is free), then it follows
 * them (state 10, action 10). */
void __cdecl IsoCreateDroneC(uint8_t *iso, int32_t path)
{
    g_iso = iso;
    uint32_t n = (uint32_t)(path - 1);
    if (n >= 8) {
        status_text((const char *)ORIG_PTR(0x10146ad8), 0);
        return;
    }
    uint8_t *t = I(uint8_t *, 0x197c);
    if (!P(int32_t, P(uint8_t *, t, 0), P(int32_t, t, 0x2c) * I(int32_t, 0x106b) * 4 + 0x78))
        return;
    uint32_t id = IsoAddUnitC(iso, 0, I(uint32_t, 0x106b), I(uint32_t, 0x106b) & 3, I(int32_t, 0x106f), I(uint32_t, 0x1073),
                              6, 0, 1, 0) & 0xffff;
    if (!id) {
        status_text((const char *)ORIG_PTR(0x10146aec), 0);
        return;
    }
    I(uint16_t, 0x1856) = (uint16_t)id;
    const uint8_t *pts = G(const uint8_t *, 0x10146aa8 + n * 4);
    marks_clear();
    int32_t first = 0, prev = 0;
    for (int32_t i = 0; i < G(int32_t, 0x10146a88 + n * 4); i++) {
        uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
        int32_t k = vector_new(P(uint8_t, u, 0x14), P(uint8_t, u, 0xc));
        if (k < 0) {
            g_strcpy((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x10146b00));
            return;
        }
        P(uint8_t, NODE(k), 8)++;
        P(int16_t, NODE(k), 4) = (int16_t)*(const int32_t *)(pts + i * 9);
        P(int16_t, NODE(k), 6) = (int16_t)*(const int32_t *)(pts + i * 9 + 4);
        P(uint8_t, NODE(k), 9) = pts[i * 9 + 8];
        P(uint16_t, NODE(k), 10) |= 0x100;
        if (i)
            vector_link(prev, (int16_t)k, 1);
        else
            first = k;
        prev = k;
    }
    unit_path_follow(id, first, 1);
    unit_set_state(id, 10);
    unit_set_action(id, 10, 1, 0);
}

/* 0x10073a24 (exported): the drone is deleted */
void __cdecl IsoDestroyDroneC(uint8_t *iso)
{
    g_iso = iso;
    if (I(uint8_t **, ISO_UNITS)[I(uint16_t, 0x1856)])
        IsoDeleteUnitC(iso, I(uint16_t, 0x1856), 0);
    I(uint16_t, 0x1856) = 0;
}

/* 0x10073a87 (exported): the drone's kind and place */
void __cdecl IsoSetDroneTypeC(uint8_t *iso, uint32_t kind, int32_t x, uint32_t y)
{
    g_iso = iso;
    I(uint32_t, 0x106b) = kind;
    I(int32_t, 0x106f) = x;
    I(uint32_t, 0x1073) = y;
}
