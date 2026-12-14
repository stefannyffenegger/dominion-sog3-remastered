/* The game logic, 0x10020bea-0x10021667: saving a scenario (IsoSaveScenario, the map
 * editor's save): the counterpart of IsoLoadScenario in scenario.c. Not reached by a test. */
#include <stdio.h> /* SEEK_SET and the rest */
#include "iso_core.h"
#include "pathtable.h"
#include "sdlsave.h"
#include "scensave.h"
#include "crt.h"
#include "imports.h"
#include "platform.h"

#define g_strcpy crt_strcpy
#define g_strncpy crt_strncpy
#define g_memset memset
#define table_sum ((uint32_t(__cdecl *)(const void *, uint32_t))imp_calc_crc32) /* WAVEPLAY ordinal 48 */
#define choke_free ((void(__cdecl *)(void))(void *)&path_table_free)

/* the AI's choke points (I(0xe113)), as in scenario.c */
typedef struct __attribute__((packed)) {
    int32_t count, cap;
    PTR32_T(uint8_t *) points; /* 0x46c bytes each */
    int32_t n_links;
    PTR32_T(uint8_t *) links;  /* 0x2a bytes each */
    int32_t grid_size;
    int16_t grid_w, grid_h;
    PTR32_T(uint8_t *) grid;
} Choke;
_Static_assert(sizeof(Choke) == 0x20, "Choke");

static LONG here(PlatMmio f) { return plat_mmio_seek(f, 0, SEEK_CUR); }

static int32_t fail(PlatMmio f, int32_t code)
{
    plat_mmio_close(f);
    return code;
}

/* 0x10020bea (exported): saves the map as `name_id` (a string resource; .wxm with
 * `is_wxm`, else .wxp) titled `title_id`, for `players` players of `races` (8 entries).
 * The 0x80-byte header (+0xbf40: "WXM"/"WXP", version 1.5, the title, +0xc340, the players
 * and races, the map size) is written first and again at the end with the sections'
 * places, sizes and the checksum (+0x7c: the cells' and the object table's CRC-32): the
 * map cells (+0x1904), the objects of the object table (+0x192c, 0x800 slots of 0x12
 * bytes, the 12 first bytes of each used one; +0x1b4d of them), the tile list (+0xcda2
 * entries: 0x444 for the first 100 and every tile the map uses, else -0x444; +0x74 counts
 * and +0x76 sums the used ones), the description file (`sdl_save`), and the AI's choke
 * points when there are any (+0xe113). The unit section (+0x1b43 × 0x3a9) is recorded
 * but not written, and outside the game (+0x154 clear) recorded as empty. 0, or a
 * negative code: -0x6e no file, -0x78 header, -0x82 cells, -0x8c/-0x96 objects, -0xa0
 * tiles, -0xc3 description, -0xaa choke points, -0xbe the final header. (On the last
 * three failures outside the game the unit count stays 0, as in the original.)
 * The 6th argument is not read. (ours: scenario_save takes the names themselves, for our
 * map editor) */
int32_t __stdcall IsoSaveScenarioC(uint8_t *iso, uint32_t name_id, uint32_t title_id, int32_t players,
                                   const int32_t *races, int32_t unused, int32_t is_wxm)
{
    (void)unused;
    g_iso_SET(iso);
    return scenario_save(RtGetString(IP(void *, ISO_APP), name_id), RtGetString(IP(void *, ISO_APP), title_id),
                         players, races, is_wxm);
}

int32_t scenario_save(const char *path, const char *title, int32_t players, const int32_t *races, int32_t is_wxm)
{
    uint8_t *h = g_iso + 0xbf40;
    int32_t race[8];
    for (int i = 0; i < 8; i++)
        race[i] = races[i];
    g_strcpy((char *)(g_iso + 0x1994), path);
    PlatMmio f = plat_mmio_open((LPSTR)path, 0x11001);
    if (!f)
        return -0x6e;
    g_memset(h, 0, 0x80);
    g_strcpy((char *)h, (const char *)ORIG_PTR(is_wxm ? 0x101314c0 : 0x101314c4));
    h[4] = 1;
    h[5] = 5;
    g_strncpy((char *)h + 6, title, 0x28);
    h[0x2d] = 0;
    h[0x2e] = I(uint8_t, 0xc340);
    h[0x2f] = (uint8_t)players;
    for (int i = 0; i < 8; i++)
        h[0x30 + i] = (uint8_t)race[i];
    P(int16_t, h, 0x3a) = (int16_t)I(int32_t, ISO_MAP_W);
    P(int16_t, h, 0x38) = (int16_t)I(int32_t, ISO_MAP_H);
    P(int16_t, h, 0x74) = 0;
    P(int16_t, h, 0x7a) = 0;
    P(int32_t, h, 0x76) = 0;
    if (plat_mmio_write(f, (const char *)h, 0x80) != 0x80)
        return fail(f, -0x78);
    P(int16_t, h, 0x3c) = 0;
    P(uint32_t, h, 0x3e) = (uint32_t)P(uint16_t, h, 0x38) * P(uint16_t, h, 0x3a) * 4;
    P(LONG, h, 0x42) = here(f);
    P(uint32_t, h, 0x46) = P(uint32_t, h, 0x3e);
    if (plat_mmio_write(f, IP(const char *, 0x1904), P(LONG, h, 0x3e)) != P(LONG, h, 0x3e))
        return fail(f, -0x82);
    P(uint32_t, h, 0x7c) = table_sum(IP(void *, 0x1904), P(uint32_t, h, 0x3e));
    P(int16_t, h, 0x4a) = 0;
    P(uint32_t, h, 0x4c) = I(uint32_t, 0x1b4d) * 0xc;
    P(LONG, h, 0x50) = here(f);
    P(uint32_t, h, 0x54) = P(uint32_t, h, 0x4c);
    if (P(uint32_t, h, 0x4c)) {
        uint32_t left = P(uint32_t, h, 0x4c);
        for (int i = 0; i < 0x800; i++) {
            const char *o = IP(const char *, 0x192c) + i * 0x12;
            if (*(const int32_t *)o > 0) {
                if (plat_mmio_write(f, o, 0xc) != 0xc)
                    return fail(f, -0x8c);
                left -= 0xc;
            }
        }
        if (left) {
            plat_debug_print((const char *)ORIG_PTR(0x101314c8));
            return fail(f, -0x96);
        }
    }
    P(uint32_t, h, 0x7c) += table_sum(IP(void *, 0x192c), 0x9000);
    P(int16_t, h, 0x58) = 0;
    P(int32_t, h, 0x5a) = I(int32_t, 0xcda2) << 2;
    P(LONG, h, 0x5e) = here(f);
    P(int32_t, h, 0x62) = P(int32_t, h, 0x5a);
    if (P(int32_t, h, 0x5a)) {
        LONG written = 0;
        int32_t *tiles = winmalloc((SIZE_T)P(int32_t, h, 0x5a), 1);
        IP_SET(int32_t *, 0x1974, tiles);
        if (tiles) {
            for (int32_t i = 0; i < I(int32_t, 0xcda2); i++) {
                if (i < 100) {
                    tiles[i] = 0x444;
                    P(int32_t, h, 0x76) += 0x444;
                    P(int16_t, h, 0x74)++;
                } else {
                    tiles[i] = -0x444;
                }
            }
            for (int32_t y = 0; y < I(int32_t, ISO_MAP_H); y++) {
                int32_t at = y << (I(uint8_t, 0x1aa0) & 0x1f);
                for (int32_t x = 0; x < I(int32_t, ISO_MAP_W); x++, at++) {
                    uint32_t t = IP(uint32_t *, 0x1904)[at] & 0x7fff;
                    if (tiles[t] < 1) {
                        tiles[t] = -tiles[t];
                        P(int32_t, h, 0x76) += 0x444;
                        P(int16_t, h, 0x74)++;
                    }
                }
            }
            written = plat_mmio_write(f, (const char *)tiles, P(LONG, h, 0x5a));
        }
        if (!IP(int32_t *, 0x1974) || P(LONG, h, 0x5a) != written) {
            if (IP(int32_t *, 0x1974)) {
                winfree(IP(int32_t *, 0x1974));
                IP_SET(int32_t *, 0x1974, 0);
            }
            return fail(f, -0xa0);
        }
        winfree(IP(int32_t *, 0x1974));
        IP_SET(int32_t *, 0x1974, 0);
    }
    if (!sdl_save(path, is_wxm, players, races))
        return fail(f, -0xc3);
    int32_t units = 0;
    if (!I(int32_t, 0x154)) {
        units = I(int32_t, 0x1b43);
        I(int32_t, 0x1b43) = 0;
    }
    P(int16_t, h, 0x66) = 0;
    P(int32_t, h, 0x68) = I(int32_t, 0x1b43) * 0x3a9;
    P(LONG, h, 0x6c) = here(f);
    P(int32_t, h, 0x70) = P(int32_t, h, 0x68);
    if (IP(Choke *, 0xe113)) {
        if (!choke_prepare()) {
            choke_free();
            return fail(f, -0xaa);
        }
        Choke *c = IP(Choke *, 0xe113);
        P(int16_t, h, 0x66) = 0;
        P(int32_t, h, 0x68) = c->n_links * 0x2a + c->count * 0x46c + c->grid_size + 0xc;
        P(LONG, h, 0x6c) = here(f);
        P(int32_t, h, 0x70) = P(int32_t, h, 0x68);
        if (plat_mmio_write(f, (const char *)&c->count, 4) != 4)
            return fail(f, -0xaa);
        for (int32_t i = 0; i < c->count; i++)
            if (plat_mmio_write(f, (const char *)PTR32_GET(uint8_t *, c->points) + i * 0x46c, 0x46c) != 0x46c)
                return fail(f, -0xaa);
        if (plat_mmio_write(f, (const char *)&c->n_links, 4) != 4)
            return fail(f, -0xaa);
        for (int32_t i = 0; i < c->n_links; i++)
            if (plat_mmio_write(f, (const char *)PTR32_GET(uint8_t *, c->links) + i * 0x2a, 0x2a) != 0x2a)
                return fail(f, -0xaa);
        if (plat_mmio_write(f, (const char *)&c->grid_w, 2) != 2 || plat_mmio_write(f, (const char *)&c->grid_h, 2) != 2 ||
            plat_mmio_write(f, (const char *)PTR32_GET(uint8_t *, c->grid), c->grid_size) != c->grid_size)
            return fail(f, -0xaa);
    }
    plat_mmio_seek(f, 0, SEEK_SET);
    if (plat_mmio_write(f, (const char *)h, 0x80) != 0x80)
        return fail(f, -0xbe);
    plat_mmio_close(f);
    if (!I(int32_t, 0x154))
        I(int32_t, 0x1b43) = units;
    return 0;
}
