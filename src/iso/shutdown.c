/* The game logic, 0x100a91b5-0x100a9c54: IsoShutdownEngine, the end of a game: every
 * subsystem's tables, sprites and resources freed or unloaded and the state reset for the
 * next map. Not reached by a test. */
#include <string.h>
#include "iso_core.h"
#include "selmode.h"
#include "aicommand.h"
#include "walls.h"
#include "unitdelete.h"
#include "terrain.h"
#include "mapedit.h"
#include "tilelib.h"
#include "filelist.h"
#include "pathfind.h"
#include "sectors.h"
#include "centretext.h"
#include "pathtable.h"
#include "movement.h"
#include "threatmap.h"
#include "ringinit.h"
#include "trig.h"
#include "shutdown.h"

#define FREE_AT(off)                                                                                                   \
    do {                                                                                                               \
        if (IP(void *, off)) {                                                                                          \
            winfree(IP(void *, off));                                                                                   \
            IP_SET(void *, off, 0);                                                                                        \
        }                                                                                                              \
    } while (0)

/* every resource id of a table (rows of +0x2c words) above 0 unloaded */
static void unload_table(uint32_t off, int32_t rows)
{
    uint8_t *t = IP(uint8_t *, off);
    for (int32_t i = 0; i < rows; i++) {
        int32_t id = P(int32_t, PP(uint8_t *, t, 0), P(int32_t, t, 0x2c) * i * 4);
        if (id > 0)
            RtUnload(IP(void *, ISO_APP), (uint32_t)id);
    }
}

/* 0x100a91b5 (exported) */
int32_t __stdcall IsoShutdownEngineC(uint8_t *iso)
{
    g_iso_SET(iso);
    void *app = IP(void *, ISO_APP);
    SpriteSetBkgTransparent(IP(void *, ISO_HSL), 0);
    I(uint32_t, 0xd863) = 0;
    I(uint32_t, 0xd897) = 0;
    I(uint32_t, 0xd84f) = 0;
    I(uint32_t, 0xd837) = 0;
    IsoActivateSelectionMode(iso, 0, 0, 0);
    ai_command(0xe);
    walls_free_all();
    for (int i = 0; i < 0x28; i++) {
        uint8_t *w = g_iso + 0x1097 + i * 0x2b;
        P(uint8_t, w, 0x14) = 0;
        if (PP(void *, w, 0)) {
            SpriteEmptyQueue(IP(void *, ISO_HSL), PP(void *, w, 0));
            SpriteHide(IP(void *, ISO_HSL), PP(void *, w, 0), 1);
            PP_SET(void *, w, 0, 0);
        }
        if (PP(void *, w, 0x1f)) {
            SpriteEmptyQueue(IP(void *, ISO_HSL), PP(void *, w, 0x1f));
            SpriteHide(IP(void *, ISO_HSL), PP(void *, w, 0x1f), 1);
            RtDelete(app, P(uint32_t, w, 0x23));
            P(uint32_t, w, 0x23) = 0;
            PP_SET(void *, w, 0x1f, 0);
        }
    }
    if (IP(void *, ISO_UNITS)) {
        IsoDeleteAllUnitsC(iso);
        FREE_AT(ISO_UNITS);
    }
    FREE_AT(0xd6db);
    FREE_AT(0xd6e3);
    FREE_AT(0xd67a);
    FREE_AT(0x1984);
    FREE_AT(0x1938);
    for (int p = 0; p < 8; p++) {
        I(uint32_t, 0x1b23 + p * 4) = 0;
        I(uint32_t, 0x193c + p * 4) = 0;
        if (!I(int32_t, 0x154) && IP(void *, p * ISO_PLAYER_SIZE + 0x2dfd))
            winfree(IP(void *, p * ISO_PLAYER_SIZE + 0x2dfd)); /* (the pointer kept, as the original) */
    }
    FREE_AT(0x192c);
    FREE_AT(0xc2e5);
    FREE_AT(0xcd9e);
    for (int i = 0; i < 0x1e; i++)
        I(uint32_t, 0x1860 + i * 4) = 0;
    FREE_AT(0x18e8);
    ta_free();
    static const uint16_t res[] = {0x0, 0xc33b, 0xde2, 0xde6, 0xd686, 0x1b5d, 0x1797, 0xcda6, 0xced2, 0xcede, 0xceda, 0xcdae, 0xd6ed};
    for (unsigned k = 0; k < sizeof res / sizeof res[0]; k++)
        RtUnload(app, I(uint32_t, res[k]));
    I(uint32_t, 0x18fc) = 0;
    unload_table(0x1930, 0x186);
    unload_table(0x197c, 0xa4);
    RtUnload(app, I(uint32_t, 0xced6));
    RtUnload(app, I(uint32_t, 0xceca));
    map_free();
    tilelib_free();
    IsoUnloadMaskSubSystem(iso);
    pathfind_free();
    sectors_free();
    IsoFreeFileList(iso);
    I(uint32_t, 0xcd86) = 0;
    I(uint32_t, 0xcd82) = I(uint32_t, 0xcd86);
    I(uint32_t, 0xbf0a) = 0;
    I(uint32_t, 0xd733) = 0;
    for (int t = 0; t < 8; t++)
        for (int s = 0; s < 4; s++) {
            memset(g_iso + s * 0x31 + t * 0xc4 + 0x2ca, 0, 0x31);
            I(uint32_t, s * 0x31 + t * 0xc4 + 0x2ca) = 0xffffffff;
        }
    memset(g_iso + 0x182, 0, 0x148);
    I(uint8_t, 0xc33f) = 0;
    I(uint32_t, 0x182e) = 0;
    I(uint32_t, 0x1826) = 0;
    I(uint32_t, 0x16c) = 0;
    if (I(int32_t, 0x1af1)) {
        SpriteHide(IP(void *, ISO_HSL), IP(void *, 0x1afd), 1);
        SpriteHide(IP(void *, ISO_HSL), IP(void *, 0x1b01), 1);
        RtUnload(app, I(uint32_t, 0x1af5));
        RtUnload(app, I(uint32_t, 0x1af9));
        I(uint32_t, 0x1af1) = 0;
        I(uint32_t, 0x1b05) = 0xffffffff;
        I(uint32_t, 0x1b09) = 0xffffffff;
    }
    G(uint32_t, 0x1017df54) = 0;
    if (I(int32_t, 0xbe71)) {
        I(uint32_t, 0xbe71) = 0;
        I(uint32_t, 0xbec1) = 0;
        for (int i = 0; i < 8; i++) {
            RtDelete(app, I(uint32_t, 0xbe81 + i * 4));
            I(uint32_t, 0xbea1 + i * 4) = 0;
        }
        SpriteHide(IP(void *, ISO_HSL), IP(void *, 0xbe79), 1);
        I(uint32_t, 0xbe79) = 0;
        RtUnload(app, I(uint32_t, 0xbe75));
        RtUnload(app, I(uint32_t, 0xbe7d));
    }
    hide_text();
    path_table_free();
    move_buffer_free();
    occ_free();
    rings_free();
    colormap_free();
    return 1;
}
