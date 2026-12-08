/* The game logic, 0x100944b2-0x10094a25: the colour lookup tables for the engine's blitter:
 * clutNN.dat (64 KB, table 2) and blut.dat (1280 bytes, widened to ints, table 1), and the
 * blitter effect a sprite gets by its kind. */
#include "iso_core.h"
#include "clut.h"
#include "platform.h"
#include "strfmt.h"

/* IsoLoadClut (C++ name ?IsoLoadClut@@YAHPAXI@Z): loads clut<n>.dat. 0 if it cannot */
int32_t __cdecl IsoLoadClutC(uint8_t *iso, uint32_t n)
{
    char name[0x40];
    g_iso_SET(iso);
    str_printf(name, (const char *)ORIG_PTR(0x10152a70), n);
    if (IP(void *, 0x18e0))
        winfree(IP(void *, 0x18e0));
    IP_SET(void *, 0x18e0, winmalloc(0x10000, 1));
    if (!IP(void *, 0x18e0))
        return 0;
    str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x10152a7c), 0x10000, name);
    plat_debug_print((const char *)(g_iso + 0xdea));
    PlatMmio h = plat_mmio_open(name, 0);
    if (!h) {
        winfree(IP(void *, 0x18e0));
        IP_SET(void *, 0x18e0, 0);
        return 0;
    }
    if (plat_mmio_read(h, IP(char *, 0x18e0), 0x10000) != 0x10000) {
        winfree(IP(void *, 0x18e0));
        IP_SET(void *, 0x18e0, 0);
        plat_mmio_close(h);
        return 0;
    }
    plat_mmio_close(h);
    RtSetBlitLookupTable(IP(void *, ISO_APP), 2, IP(void *, 0x18e0));
    return 1;
}

/* IsoLoadBlut (?IsoLoadBlut@@YAHPAX@Z): loads blut.dat. 0 if it cannot (when only one of
 * the two allocations fails, the other is not freed, as in the original) */
int32_t __cdecl IsoLoadBlutC(uint8_t *iso)
{
    char name[0x40];
    g_iso_SET(iso);
    str_printf(name, (const char *)ORIG_PTR(0x10152aa8));
    if (IP(void *, 0x185c))
        winfree(IP(void *, 0x185c));
    IP_SET(uint32_t *, 0x185c, winmalloc(0x1400, 1));
    uint8_t *raw = winmalloc(0x500, 1);
    if (!IP(void *, 0x185c) || !raw)
        return 0;
    str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x10152ab4), 0x1400, name);
    plat_debug_print((const char *)(g_iso + 0xdea));
    PlatMmio h = plat_mmio_open(name, 0);
    if (!h) {
        winfree(IP(void *, 0x185c));
        winfree(raw);
        IP_SET(void *, 0x185c, 0);
        return 0;
    }
    if (plat_mmio_read(h, (char *)raw, 0x500) != 0x500) {
        winfree(IP(void *, 0x185c));
        winfree(raw);
        IP_SET(void *, 0x185c, 0);
        plat_mmio_close(h);
        return 0;
    }
    for (int k = 0; k < 0x500; k++)
        IP(uint32_t *, 0x185c)[k] = raw[k];
    winfree(raw);
    plat_mmio_close(h);
    RtSetBlitLookupTable(IP(void *, ISO_APP), 1, IP(void *, 0x185c));
    return 1;
}

/* IsoSetBlitProc (0x100944b2): sets the game state pointer, then the sprite's blitter effect
 * by its kind: 0x12f none, 0x194 effect 2, 0x25e effect 3 and 0x2c3 effect 3 (variant 1), these
 * three only with +0x120 set; 0x1f9 effect 1 with +0x13c set */
void __cdecl IsoSetBlitProc(uint8_t *iso, void *sprite, uint32_t kind)
{
    g_iso_SET(iso);
    if (!sprite)
        return;
    switch (kind) {
    case 0x12f:
        SpriteSetBlitFX(sprite, 0, 0);
        break;
    case 0x194:
        if (I(int32_t, 0x120))
            SpriteSetBlitFX(sprite, 2, 0);
        break;
    case 0x1f9:
        if (I(int32_t, 0x13c))
            SpriteSetBlitFX(sprite, 1, 0);
        break;
    case 0x25e:
        if (I(int32_t, 0x120))
            SpriteSetBlitFX(sprite, 3, 0);
        break;
    case 0x2c3:
        if (I(int32_t, 0x120))
            SpriteSetBlitFX(sprite, 3, 1);
        break;
    }
}

/* 0x10094774 (exported): the colour lookup tables (+0x18e0, +0x185c) are freed and the
 * engine's blit tables 1 and 2 cleared. Not reached by a test. */
void __cdecl IsoFreeColorLookUpTablesC(uint8_t *iso)
{
    g_iso_SET(iso);
    if (IP(void *, 0x18e0)) {
        winfree(IP(void *, 0x18e0));
        IP_SET(void *, 0x18e0, 0);
    }
    if (IP(void *, 0x185c)) {
        winfree(IP(void *, 0x185c));
        IP_SET(void *, 0x185c, 0);
    }
    RtSetBlitLookupTable(IP(void *, ISO_APP), 1, 0);
    RtSetBlitLookupTable(IP(void *, ISO_APP), 2, 0);
}
