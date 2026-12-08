/* The game logic, 0x1004f90d-0x100508bc: a developer's tool that builds AISTRUCT.BLD,
 * where the computer player looks up how far from each structure to place each other one
 * (the cheat code GENERATE AI FOOTPRINTS, switched off). Not reached by a test. */
#include "iso_core.h"
#include "engineexp.h"
#include "footprint.h"
#include "tilepos.h"
#include "aifoot.h"
#include "platform.h"

#define STEP ((const int8_t *)ORIG_PTR(0x1013b468)) /* dx, dy per direction, even and odd rows */
#define CELLS(x, y) IP(uint32_t *, 0x1904)[((uint32_t)(y) << (I(uint8_t, 0x1aa0) & 0x1f)) + (x)]

/* 0x1004f90d: player `player`'s sight bit in map cells' byte 2 (+0x1904), set or cleared,
 * over the round mask of `radius` (0x10118038) centred on map point (x, y) */
void __cdecl sight_mark(uint8_t player, int32_t x, uint32_t y, int16_t radius, int32_t set)
{
    int a, b;
    IsoVTilePosC(g_iso, &x, &y, &a, &b);
    int32_t cx = x;
    uint32_t cy = y;
    for (int32_t i = 0; i < radius; i++) {
        cx += STEP[4 * 4 + (cy & 1) * 2];
        cy += (uint32_t)(int32_t)STEP[4 * 4 + (cy & 1) * 2 + 1];
    }
    const char *mask = GP(const char *, 0x10118038 + radius * 4);
    for (int16_t r = 0; r <= (int16_t)(radius * 2); r++) {
        int32_t px = cx;
        uint32_t py = cy;
        cx += STEP[1 * 4 + (cy & 1) * 2];
        cy += (uint32_t)(int32_t)STEP[1 * 4 + (cy & 1) * 2 + 1];
        for (int16_t c = 0; c <= (int16_t)(radius * 2); c++) {
            if (*mask && px >= 0 && px < I(int32_t, ISO_MAP_W) && (int32_t)py >= 0 && (int32_t)py < I(int32_t, ISO_MAP_H)) {
                uint32_t v = CELLS(px, py), seen = v >> 16;
                seen = set ? (seen | 1u << (player & 0x1f)) : (seen & ~(1u << (player & 0x1f)));
                CELLS(px, py) = (seen & 0xff) << 16 | (v & 0xff00ffff);
            }
            px += STEP[7 * 4 + (py & 1) * 2];
            py += (uint32_t)(int32_t)STEP[7 * 4 + (py & 1) * 2 + 1];
            mask++;
        }
    }
}

/* the structure's footprint cell value at row r, column c (+0x18f8) */
static int32_t fp_cell(int32_t shape, int32_t r, int32_t c)
{
    uint8_t *t = IP(uint8_t *, 0x18f8);
    int32_t w = P(int32_t, t, 0x30);
    return P(int32_t, PP(uint8_t *, t, 0), P(int32_t, t, 0x2c) * w * shape * 4 + w * r * 4 + c * 4);
}

/* each footprint cell of `shape` laid out from the anchor (ax, ay) at map point (0, 0) */
#define FOR_CELLS(shape, ax, ay, body)                                                          \
    for (int32_t r = 0; r < 9; r++)                                                             \
        for (int32_t c = 0; c < 5; c++) {                                                       \
            int32_t v = fp_cell(shape, r, c);                                                   \
            if (v < 1)                                                                          \
                continue;                                                                       \
            int32_t px = c * 0x40 + ((r & 1) ? 0x20 : 0) - (ax), sx, sy;                        \
            uint32_t py = (uint32_t)(r * 0x10) - (uint32_t)(ay);                                \
            int32_t at = IsoVTilePosC(g_iso, &px, &py, &sx, &sy);                               \
            uint32_t *cell = &IP(uint32_t *, 0x1934)[at];                                        \
            if (*cell >> 14 & 1)                                                                \
                continue;                                                                       \
            body                                                                                \
        }

/* 0x1004fbc4: for each side (4) and structure type 0x10-0x21 (not 0x16), the structure
 * is put at map point (0, 0) as player 0 (its footprint in the cells, its sight); then for
 * every other type (not 0x16, 0x17) and each of 8 directions (16-bit steps of 0x40/0x20
 * and 0x10) the first point out from there where that structure may be built
 * (`IsoCheckFootprintC`, as placing) is kept; then the structure is taken out again (its
 * cells cleared, marked taken where the tile is solid). The table (0xa200 bytes: side x
 * 0x2880 + type x 0x240 + other x 0x20 + direction x 4) goes to AISTRUCT.BLD; 0 when that
 * fails (the file is deleted). The original keeps the table in a 0xa1d8-byte stack buffer,
 * so its last entries land beyond it; ours is a full, zeroed buffer. A direction where no
 * place is ever found would make it search forever, as in the original. */
int32_t __stdcall ai_footprints(uint8_t *iso)
{
    static const int16_t dirs[16] = {0x40, 0, 0x20, 0x10, 0, 0x20, -0x20, 0x10, -0x40, 0, -0x20, -0x10, 0, -0x20, 0x20, -0x10};
    static uint8_t table[0xa200];
    g_iso_SET(iso);
    memset(table, 0, sizeof table);
    for (uint16_t side = 0; side < 4; side++) {
        for (uint16_t type = 0x10; type < 0x22; type++) {
            if (type == 0x16)
                continue;
            int32_t kind = side + type * 4;
            uint8_t *k = IP(uint8_t *, 0x197c);
            int32_t shape = PP(int32_t *, k, 0)[P(int32_t, k, 0x2c) * kind + 0x22];
            int32_t ax = 0, ay = 0;
            for (int32_t r = 0; r < 9; r++)
                for (int32_t c = 0; c < 5; c++) {
                    int32_t v = fp_cell(shape, r, c);
                    if (v == 2 || v == 4 || v == 6 || v == 8) {
                        ay = r << 4;
                        ax = c * 0x40 + ((r & 1) ? 0x20 : 0);
                    }
                }
            FOR_CELLS(shape, ax, ay, {
                switch (v) {
                case 1:
                case 2:
                    *cell |= 1;
                    *cell |= 2;
                    if (v == 2)
                        *cell |= 8;
                    break;
                case 3:
                case 4:
                    *cell = 0x2000;
                    break;
                case 5:
                case 6:
                    *cell = 0x1000;
                    *cell &= 0xfffffffc;
                    break;
                }
                if (v != 3 && v != 5)
                    *cell = (*cell & 0xf001ffff) | 0x10000;
            })
            int16_t radius = G(int16_t, 0x10118798 + type * 2);
            sight_mark(0, 0, 0, radius, 1);
            IsoSetDebugModeC(g_iso, 0xc800);
            IsoResetTileSet(g_iso);
            IsoRefreshScreen(g_iso);
            for (uint16_t other = 0x10; other < 0x22; other++) {
                if (other == 0x16 || other == 0x17)
                    continue;
                int32_t kind2 = side + other * 4;
                for (uint16_t d = 0; d < 8; d++) {
                    int32_t x0 = 0, sx = 0, sy = 0;
                    uint32_t y0 = 0;
                    IsoVTilePosC(g_iso, &x0, &y0, &sx, &sy);
                    do {
                        sx += dirs[d * 2];
                        sy += dirs[d * 2 + 1];
                    } while (IsoCheckFootprintC(g_iso, (uint32_t)kind2, sx, (uint32_t)sy, 0, 0, 0, 1) < 1);
                    uint8_t *e = table + (type - 0x10) * 0x240 + (other - 0x10) * 0x20 + side * 0x2880 + d * 4;
                    P(int16_t, e, 0) = (int16_t)sx;
                    P(int16_t, e, 2) = (int16_t)sy;
                }
            }
            FOR_CELLS(shape, ax, ay, {
                *cell = 0;
                if (*(PTR32_AT(int32_t *, (IP(uint8_t *, 0xd755) + (CELLS(px, py) & 0x7fff) * 4), 0)))
                    *cell |= 1;
            })
            sight_mark(0, 0, 0, radius, 0);
        }
    }
    PlatMmio f = plat_mmio_open((LPSTR)ORIG_PTR(0x1013d780), 0x1001);
    if (!f)
        return 0;
    if (!plat_mmio_write(f, (const char *)table, 0xa200)) {
        plat_mmio_close(f);
        plat_mmio_open((LPSTR)ORIG_PTR(0x1013d790), 0x200);
        return 0;
    }
    plat_mmio_close(f);
    return 1;
}
