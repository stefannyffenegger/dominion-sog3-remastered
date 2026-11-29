/* The game logic, 0x100b0837-0x100b18a7: "ISO_AddBridge", placing a bridge (kinds 0x88-0x9f)
 * one segment at a time. Each call makes one unit record and calls itself for the next
 * segment, (+-0x40, +-0x20) further along its direction, until the length runs out. The
 * segments are chained: +0xf8 the one before, +0xf6 the one after. The result is the
 * first segment's id; 0 or a negative code when it fails (the reason in 0x1017df58). */
#include "iso_core.h"
#include "netids.h"
#include "netunitmsg.h"
#include "tilepos.h"
#include "relay.h"
#include "unitlists.h"
#include "unitinfo.h"
#include "playerstate.h"
#include "buildinfo.h"
#include "netupgrade.h"
#include "power.h"
#include "groundobj.h"
#include "recon.h"
#include "ailists.h"
#include "structcmd.h"
#include "unitcolor.h"
#include "bridgeadd.h"

#define FAIL G(uint8_t, 0x1017df58)
#define NETBUILT G(int32_t, 0x1017df50)
#define TYPES I(uint8_t *, 0x197c)
#define TYPE_VALUE(kind, off) P(uint32_t, P(uint8_t *, TYPES, 0), (off) + P(int32_t, TYPES, 0x2c) * (kind) * 4)
#define IsoCheckBridgeFootprint                                                                                     \
    ORIG(int32_t(__stdcall *)(uint8_t *, uint32_t, int32_t, uint32_t, int32_t, uint32_t, int32_t *, int32_t), 0x100f1079)
typedef void(__cdecl *setup_fn)(uint32_t, uint32_t, uint32_t, int32_t, int32_t, uint32_t, uint32_t, uint32_t);

static uint8_t *U(uint32_t id) { return I(uint8_t **, ISO_UNITS)[id & 0xffff]; }

/* `placed` (bit 0 of the create flags): built in the game rather than by the map. `next`
 * is 1 for the later segments, which get `len` (what is left of the length, two per
 * segment) and `prev` (the segment before). The first segment takes its length from the
 * footprint check and becomes the start piece (type value +0x4c along directions 1 and 7,
 * +0x48 along 3 and 5); the middle ones keep the kind; the last (len below 3) becomes the
 * end piece (the other value). In a network game the ids come from the shared pool and the
 * build is announced. (The original also prints a debug line, switched off.) */
uint32_t __cdecl bridge_add(uint32_t player, uint32_t kind, uint32_t a3, int32_t x, uint32_t y, uint32_t dir,
                            uint32_t placed, int32_t time, uint32_t level, uint32_t a10, int32_t next, int32_t len,
                            int32_t prev, int32_t a14, int32_t want)
{
    uint32_t first = kind, orig = kind;
    int32_t dx = 0, dy = 0, run;
    uint16_t id = 0;
    uint8_t got[4];
    DebugStr((const char *)ORIG_PTR(0x10157ee0), player, kind, x, y, dir);
    DebugStr((const char *)ORIG_PTR(0x10157f18), level, dir);
    int tx = x, ta, tb;
    uint32_t ty = y;
    IsoVTilePosC(g_iso, &tx, &ty, &ta, &tb);
    if (G(int16_t, 0x10118d84))
        ring_hide(G(int16_t, 0x10118d84));
    if (placed || (!I(int32_t, 0x154) && !I(int32_t, 0xdaae))) {
        switch (dir) {
        case 1: dx = 0x40; dy = 0x20; break;
        case 3: dx = -0x40; dy = 0x20; break;
        case 5: dx = -0x40; dy = -0x20; break;
        case 7: dx = 0x40; dy = -0x20; break;
        }
        if (!next) {
            len = IsoCheckBridgeFootprint(g_iso, kind, x, y, I(int32_t, 0x154), player, &run, 1);
            if (!len) {
                FAIL = 0x13;
                return 0;
            }
            NETBUILT = I(int32_t, 0x148);
            if (dir == 1 || dir == 7)
                kind = TYPE_VALUE(kind, 0x4c);
            else if (dir == 3 || dir == 5)
                kind = TYPE_VALUE(kind, 0x48);
            DebugStr((const char *)ORIG_PTR(0x10157f30), len, kind);
        } else if (len < 3) {
            len = 0;
            if (dir == 1 || dir == 7)
                kind = TYPE_VALUE(kind, 0x48);
            else if (dir == 3 || dir == 5)
                kind = TYPE_VALUE(kind, 0x4c);
        }
    }
    if (I(int32_t, 0x175) && !NETBUILT) {
        net_take_ids(&id, got, 1);
        if (prev < 1)
            len = got[0] * 2 + 2;
    } else {
        id = (uint16_t)(want > 0 ? want : I(int32_t, 0x1ad1));
    }
    if (!id || id >= 2000) {
        FAIL = 1;
        return 0xfffffff6;
    }
    if (!I(uint8_t **, ISO_UNITS)[id])
        I(uint8_t **, ISO_UNITS)[id] = winmalloc(0x3a9, 1);
    I(uint32_t, 0x1ad1) = unit_id_free() & 0xffff;
    if (!U(id)) {
        FAIL = 0x14;
        return 0xffffffe2;
    }
    uint8_t *u = U(id);
    P(int32_t, u, 0x18) = -1;
    P(uint16_t, u, 0x395) = id;
    unit_set_1b1(id, 0xffff);
    P(uint16_t, u, 0xf8) = (uint16_t)prev;
    P(uint16_t, u, 0xf6) = 0;
    if (prev)
        P(uint16_t, U((uint32_t)prev), 0xf6) = id;
    if (I(int32_t, 0x175) && NETBUILT && I(int32_t, 0x17f5) == 4) {
        int32_t sent;
        if (len < 2)
            sent = net_send_build(id, player, kind, a3, x, y, dir, placed, time, 2);
        else if (prev < 1)
            sent = net_send_build(id, player, orig, a3, x, y, dir, placed, time, 0);
        else
            sent = net_send_build(id, player, kind, a3, x, y, dir, placed, time, 1);
        if (!sent)
            DebugStr((const char *)ORIG_PTR(len < 2 ? 0x10157f88 : prev < 1 ? 0x10157f68 : 0x10157f48), id);
    }
    P(uint32_t, u, 0xc) = kind;
    P(uint32_t, u, 0x10) = kind & 0xfffffffc;
    P(uint8_t *, u, 0x32) = P(uint8_t *, TYPES, 0) + P(uint32_t, u, 0xc) * P(int32_t, TYPES, 0x2c) * 4;
    P(int32_t, u, 0x149) = (!a14 && time && placed) ? time : 0;
    int32_t anim = P(int32_t, P(uint8_t *, u, 0x32), 0);
    if (anim < 1 || !RtLoad(I(void *, ISO_APP), (uint32_t)anim)) {
        FAIL = 4;
        return 0xffffffb0;
    }
    if (!I(uint32_t, 0xc33b) || !RtLoad(I(void *, ISO_APP), I(uint32_t, 0xc33b))) {
        FAIL = 5;
        return 0xffffffb0;
    }
    P(uint32_t, u, 0) = RtCopy(I(void *, ISO_APP), I(uint32_t, 0xc33b));
    RtLoad(I(void *, ISO_APP), P(uint32_t, u, 0));
    P(void *, u, 8) = ((void **)RtGetResource(I(void *, ISO_APP), (uint32_t)anim))[1];
    P(void *, u, 4) = ((void **)RtGetResource(I(void *, ISO_APP), P(uint32_t, u, 0)))[1];
    unsigned type = RtGetResType(I(void *, ISO_APP), P(uint32_t, u, 0));
    if (!P(uint32_t, u, 0) || !P(void *, u, 4) || !P(void *, u, 8) || type != 0x14) {
        FAIL = 6;
        return 0xffffffa6;
    }
    I(uint32_t, 0x1858) = P(uint32_t, u, 0);
    if (I(int32_t, 0x175))
        sprite_color_set(P(uint32_t, u, 4), I(uint32_t, player * ISO_PLAYER_SIZE + 0x1ba2), (int32_t)kind, 0, 0);
    unit_list_add(id);
    I(int32_t, 0xd65a + player * 4)++;
    P(uint8_t, u, 0xf1) = !placed;
    setup_fn setup = G(setup_fn, 0x101545b8 + kind * 0x44);
    if (setup)
        setup(id, a3, player, x, (int32_t)y, 0, level, a10);
    P(uint16_t, u, 0xf8) = (uint16_t)prev;
    P(uint16_t, u, 0xf6) = 0;
    if (prev)
        P(uint16_t, U((uint32_t)prev), 0xf6) = id;
    P(uint32_t, u, 0x3e) &= 0xfffffff7;
    P(uint32_t, u, 0x3e) |= 0x400;
    P(uint32_t, u, 0x10e) = (P(uint32_t, u, 0x10e) & 0xffff7fff) | (placed & 1) << 15;
    I(int32_t, player * ISO_PLAYER_SIZE + 0x1b8b)++;
    player_unit_built(player, (uint8_t)P(uint32_t, u, 0xc));
    if (I(int32_t, 0x154)) {
        if (I(int32_t, 0x17f5) == 4)
            build_level_update(P(uint32_t, u, 0x10), (uint8_t)player, (uint8_t)level, 1);
        else if (I(int32_t, 0x17f5) == 1 && (int32_t)level > 1)
            net_send_upgrade(id);
    }
    if (P(int32_t, u, 0x10) > 0x3f) {
        power_mark_all(1);
        if (!placed)
            structure_ground_object(u, 0);
    }
    if (!a14 && (placed || (!I(int32_t, 0x154) && !I(int32_t, 0xdaae))) && len >= 2)
        bridge_add(player, first, a3, x + dx, y + dy, dir, placed, time + 8, level, a10, 1, len - 2, id, 0, 0);
    else if (placed) {
        recon_rescout();
        if (P(uint16_t, u, 0xf8))
            bridge_link(id, 0);
    }
    if (!I(int32_t, 0x154)) {
        uint8_t *rec = winmalloc(10, 1);
        P(uint8_t *, u, 0x3a1) = rec;
        rec[0] = 0;
        P(uint32_t, rec, 1) = 0;
        P(uint8_t, u, 0x15) = 1;
        I(int32_t, 0xdab2)++;
        P(int32_t, P(uint8_t *, u, 0x3a1), 6) = I(int32_t, 0xdab2);
    } else {
        P(uint8_t, u, 0x15) = 0;
    }
    P(uint8_t, u, 0x79) = (uint8_t)dir;
    FAIL = 0;
    if (I(int32_t, 0x154) && player_is_ai((int32_t)player))
        struct_set_repair(id, 0, 1);
    return id;
}
