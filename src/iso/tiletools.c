/* The game logic, 0x1004f45a-0x1004f90d: the map editor's tile tools (exported). Not
 * reached by a test. */
#include "iso_core.h"
#include "shade.h"
#include "tilelib.h"
#include "tiletools.h"

#define tile_merge ORIG(void(__cdecl *)(void *, void *, uint32_t, uint32_t, int, int, uint32_t, uint32_t), 0x100f49e8)
#define dib_free ORIG(void(__stdcall *)(void *), 0x100f49ee)
#define g_strdup ORIG(char *(__cdecl *)(const char *), 0x100f72e0)
#define g_strstr ORIG(char *(__cdecl *)(const char *, const char *), 0x100f6aa0)

/* 0x1004f45a: draws tile `tile` (of the tile list +0xd755) at (x, y) into sprite `res`
 * (loaded; its +0x10 bit 6 set), or with `clear` clears the sprite. 0 when the sprite or
 * the tile is missing. The original hands the drawing an unset 32-byte stack area as the
 * tile instead of the tile it looked up (see HIDDEN_AND_UNUSED.md); ours a zeroed one. */
int32_t __stdcall IsoBuildSuperTileC(uint8_t *iso, uint32_t res, int32_t tile, int32_t x, int32_t y, int32_t clear)
{
    g_iso = iso;
    if (!RtLoad(I(void *, ISO_APP), res) || !I(void *, 0xd755))
        return 0;
    RtDib *dib = *(RtDib **)RtGetResource(I(void *, ISO_APP), res);
    P(uint32_t, dib, 0x10) |= 0x40;
    void *t = I(void **, 0xd755)[tile];
    if (!dib || !t)
        return 0;
    if (clear) {
        memset(dib->bits, 0, dib->height * dib->pitch);
        return 1;
    }
    uint8_t unset[0x20] = {0};
    tile_merge(dib, unset, 0x40, 0x20, x, y, 0, 0);
    return 1;
}

/* 0x1004f563: for every tile of tile library `name_id` (loaded whole; with `shade` not -1
 * at that shade level first), its most common colour among 10-0xf5 (or that colour's
 * shade, +0xc31b, with a shade), written one byte a tile to the library's name with the
 * extension's last letter 'H' (".TL2" -> ".TLH"). 0 on any failure (a failed write deletes
 * the file). The copy of the name is never freed, as in the original. */
int32_t __stdcall IsoBuildTileHistogramFileC(uint8_t *iso, uint32_t name_id, uint32_t unused, int32_t shade)
{
    g_iso = iso;
    if (shade != -1 && !IsoSetShadeLevel(iso, unused, 1, shade))
        return 0;
    char *name = (char *)RtGetString(I(void *, ISO_APP), name_id);
    if (!tilelib_load(name, 0, 0, 0, 1))
        return 0;
    int32_t n = I(int32_t, 0xcda2);
    uint8_t *out = winmalloc((SIZE_T)n, 1);
    if (!out)
        return 0;
    RtDib *d = (RtDib *)SpriteDibCreate(0x40, 0x20, 1, 8);
    if (!d) {
        winfree(out);
        return 0;
    }
    for (int32_t t = 0; t < n; t++) {
        int32_t count[256];
        memset(count, 0, sizeof count);
        memset(d->bits, 0, 0x800);
        SpriteDibMerge(d, I(RtDib **, 0x196c)[t], 0x40, 0x20, 0, 0, 0, 0);
        for (int i = 0; i < 0x800; i++)
            count[d->bits[i]]++;
        int32_t best = 10;
        for (int c = 0xb; c < 0xf6; c++)
            if (count[best] < count[c])
                best = c;
        out[t] = shade == -1 ? (uint8_t)best : I(uint8_t *, 0xc31b)[best * 4];
    }
    dib_free(d);
    char *path = g_strdup(name);
    char *ext;
    if (!path || !(ext = g_strstr(path, (const char *)ORIG_PTR(0x1013d778)))) {
        winfree(out);
        return 0;
    }
    ext[3] = 'H';
    HMMIO f = mmioOpenA(path, NULL, 0x1001);
    if (!f) {
        winfree(out);
        return 0;
    }
    if (!mmioWrite(f, (const char *)out, n)) {
        mmioClose(f, 0);
        mmioOpenA(path, NULL, 0x200);
        winfree(out);
        return 0;
    }
    mmioClose(f, 0);
    winfree(out);
    return 1;
}
