/* The game logic, 0x100b0837-0x100b18a7: "ISO_AddBridge", placing a bridge (kinds 0x88-0x9f)
 * one segment at a time. Each call makes one unit record and calls itself for the next
 * segment, (+-0x40, +-0x20) further along its direction, until the length runs out. The
 * segments are chained: +0xf8 the one before, +0xf6 the one after. The result is the
 * first segment's id; 0 or a negative code when it fails (the reason in 0x1017df58). */
#include "iso_core.h"
#include "footprint.h"
#include "walls.h"
#include "tilemarks.h"
#include "status.h"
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
#include "strfmt.h"

#define FAIL G(uint8_t, 0x1017df58)
#define NETBUILT G(int32_t, 0x1017df50)
#define TYPES IP(uint8_t *, 0x197c)
#define TYPE_VALUE(kind, off) P(uint32_t, PP(uint8_t *, TYPES, 0), (off) + P(int32_t, TYPES, 0x2c) * (kind) * 4)
typedef void(__cdecl *setup_fn)(uint32_t, uint32_t, uint32_t, int32_t, int32_t, uint32_t, uint32_t, uint32_t);

static uint8_t *U(uint32_t id) { return IPA(uint8_t *, ISO_UNITS, id & 0xffff); }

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
    if (!IPA(uint8_t *, ISO_UNITS, id))
        IPA_SET(uint8_t *, ISO_UNITS, id, winmalloc(0x3a9, 1));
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
    PP_SET(uint8_t *, u, 0x32, PP(uint8_t *, TYPES, 0) + PTR32_OFF(P(uint32_t, u, 0xc) * P(int32_t, TYPES, 0x2c) * 4));
    P(int32_t, u, 0x149) = (!a14 && time && placed) ? time : 0;
    int32_t anim = P(int32_t, PP(uint8_t *, u, 0x32), 0);
    if (anim < 1 || !RtLoad(IP(void *, ISO_APP), (uint32_t)anim)) {
        FAIL = 4;
        return 0xffffffb0;
    }
    if (!I(uint32_t, 0xc33b) || !RtLoad(IP(void *, ISO_APP), I(uint32_t, 0xc33b))) {
        FAIL = 5;
        return 0xffffffb0;
    }
    P(uint32_t, u, 0) = RtCopy(IP(void *, ISO_APP), I(uint32_t, 0xc33b));
    RtLoad(IP(void *, ISO_APP), P(uint32_t, u, 0));
    PP_SET(void *, u, 8, PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), (uint32_t)anim), 1));
    PP_SET(void *, u, 4, PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), P(uint32_t, u, 0)), 1));
    unsigned type = RtGetResType(IP(void *, ISO_APP), P(uint32_t, u, 0));
    if (!P(uint32_t, u, 0) || !PP(void *, u, 4) || !PP(void *, u, 8) || type != 0x14) {
        FAIL = 6;
        return 0xffffffa6;
    }
    I(uint32_t, 0x1858) = P(uint32_t, u, 0);
    if (I(int32_t, 0x175))
        sprite_color_set(P(uint32_t, u, 4), I(uint32_t, player * ISO_PLAYER_SIZE + 0x1ba2), (int32_t)kind, 0, 0);
    unit_list_add(id);
    I(int32_t, 0xd65a + player * 4)++;
    P(uint8_t, u, 0xf1) = !placed;
    setup_fn setup = GP(setup_fn, 0x101545b8 + kind * 0x44);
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
        PP_SET(uint8_t *, u, 0x3a1, rec);
        rec[0] = 0;
        P(uint32_t, rec, 1) = 0;
        P(uint8_t, u, 0x15) = 1;
        I(int32_t, 0xdab2)++;
        P(int32_t, PP(uint8_t *, u, 0x3a1), 6) = I(int32_t, 0xdab2);
    } else {
        P(uint8_t, u, 0x15) = 0;
    }
    P(uint8_t, u, 0x79) = (uint8_t)dir;
    FAIL = 0;
    if (I(int32_t, 0x154) && player_is_ai((int32_t)player))
        struct_set_repair(id, 0, 1);
    return id;
}

/* 0x100f1079 (exported, stdcall): whether a bridge of `type` can be placed with its
 * footprint's corner cell (value 8) at (x, y) for `player`, and in which direction it runs
 * (`*dir`: 7 and 3 for types 0x88-0x90, 5 and 1 for 0x94-0x9c; the highest one left).
 * The placing cursor (+0x182a) is shown unless placing (`placing`; hidden with +0x17d and
 * +0x174 not negative: -1). Every footprint cell must be inside the map ("bridge base is
 * obstructed"), seen by a local player with fog ("Unable to build on fogged terrain"),
 * and free. From the edge cells (values 8/0x1b or 0xd/0x17 for one way, 8/0x19 or 0xb/0x15
 * for the other) the way over water is followed up to 24 cells: it must reach water (a
 * blocked cell whose tile takes no marks) and then three free cells beyond; a structure or
 * wall in the way ("bPathBlocked = TRUE" in +0xdea) blocks it. With `power`, the place must
 * be in reach of the player's power (unless the cheat 0x10118030): "Structure out of power
 * range", "Insufficient power upon placement". The result: the longest way found in that
 * direction (its cell count), or 0 ("unable to build bridge here", "bridge path blocked") */
uint32_t __stdcall IsoCheckBridgeFootprint(uint8_t *iso, uint32_t type, int32_t x, uint32_t y, int32_t power,
                                           uint32_t player, int32_t *dir, int32_t placing)
{
    g_iso_SET(iso);
    int32_t no_dir;
    if (!dir)
        dir = &no_dir; /* (the AI's site test passes none; the original then writes to address 0) */
    char open[8] = {0};
    uint8_t len[9] = {0};
    int32_t blocked = 0, in_reach = 0, horizontal = 0;
    if (I(int32_t, 0x154) && *IP(int32_t *, 0x182a) != -1) {
        if (I(uint8_t, 0x17d) && !placing && I(int8_t, 0x174) >= 0) {
            SpriteHide(IP(void *, ISO_HSL), PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), *IP(uint32_t *, 0x182a)), 1), 1);
            return 0xffffffff;
        }
        if (!placing) {
            void *spr = PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), *IP(uint32_t *, 0x182a)), 1);
            P(uint32_t, spr, 0xec) = 0;
            SpriteShow(IP(void *, ISO_HSL), spr, P(uint32_t, spr, 0x74), 1);
        }
    }
    int32_t x0 = 0x20 - I(int32_t, 0xd709), y0 = 0x10 - I(int32_t, 0xd71e), x1 = I(int32_t, 0xd709) - 0x20, y1 = I(int32_t, 0xd71e) - 0x10;
    int32_t kind = (int32_t)(type & 0xfffffffc);
    if (kind > 0x87 && kind < 0x91) {
        open[7] = open[3] = 1;
        horizontal = 0;
    }
    if (kind > 0x93 && kind < 0x9d) {
        open[5] = open[1] = 1;
        horizontal = 1;
    }
    uint8_t *ft = IP(uint8_t *, 0x197c), *fp = IP(uint8_t *, 0x18f8);
    int32_t row = P(int32_t, PP(uint8_t *, ft, 0), 0x88 + P(int32_t, ft, 0x2c) * (int32_t)type * 4);
#define FOOT(r, c) P(int32_t, PP(uint8_t *, fp, 0), P(int32_t, fp, 0x30) * (r) * 4 + P(int32_t, fp, 0x2c) * P(int32_t, fp, 0x30) * row * 4 + (c) * 4)
    int32_t oy = 0, ox = 0;
    for (int32_t r = 0; r < 9; r++)
        for (int32_t c = 0; c < 5; c++)
            if (FOOT(r, c) == 8) {
                oy = r << 4;
                ox = (r % 2 == 0) ? c << 6 : c * 0x40 + 0x20;
            }
    if (x < x0 || x1 < x || (int32_t)y < y0 || y1 < (int32_t)y) {
        status_text((const char *)ORIG_PTR(0x1015bbac), 0);
        return 0;
    }
    int px = x, a, b;
    int py = (int)y;
    IsoVTilePos(iso, &px, &py, &a, &b);
    uint8_t pl = (uint8_t)player;
    int rx = px;
    uint32_t ry = (uint32_t)py;
    if (!power || G(int32_t, 0x10118030)) {
        in_reach = 1;
    } else {
        in_reach = power_reachable(&rx, &ry, (int16_t)type, pl);
        if (in_reach)
            DebugStr((const char *)ORIG_PTR(0x1015bbc8), rx, ry);
    }
    const int8_t *step = (const int8_t *)ORIG_PTR(0x1013b468);
    for (int32_t r = 0; r < 9; r++)
        for (int32_t c = 0; c < 5; c++) {
            int32_t v = FOOT(r, c);
            if (v <= 0)
                continue;
            int cx = ((r % 2 == 0) ? c * 0x40 + x : c * 0x40 + x + 0x20) - ox;
            int cy = r * 0x10 + (int32_t)y - oy;
            if (cx < x0 || x1 < cx || cy < y0 || y1 < cy) {
                status_text((const char *)ORIG_PTR(0x1015bbf4), 0);
                return 0;
            }
            int32_t cell = IsoVTilePos(iso, &cx, &cy, &a, &b);
            if (I(uint32_t, 0x1b65) == player && I(int32_t, 0x154) &&
                !((uint8_t)(IP(uint32_t *, 0x1904)[cell] >> 24) & (uint8_t)(1 << (pl & 0x1f)))) {
                status_text((const char *)ORIG_PTR(0x1015bc10), 0);
                return 0;
            }
            uint32_t f = IP(uint32_t *, 0x1934)[((uint32_t)cy << (I(uint8_t, 0x1aa0) & 0x1f)) + cx];
            if ((f & 1) || (f >> 1 & 1) || (f >> 16 & 0xfff) || (f >> 2 & 1) || (f >> 12 & 1) || (f >> 14 & 1) || (f >> 13 & 1)) {
                status_text((const char *)ORIG_PTR(0x1015bc34), 0);
                return 0;
            }
            int32_t d;
            if (!horizontal)
                d = (v == 8 || v == 0x1b) ? 7 : (v == 0xd || v == 0x17) ? 3 : -1;
            else
                d = (v == 8 || v == 0x19) ? 5 : (v == 0xb || v == 0x15) ? 1 : -1;
            if (d < 0 || open[d] != 1)
                continue;
            int32_t wx = cx;
            uint32_t wy = (uint32_t)cy;
            int water = 0, dry_first = 0, wall = 0;
            uint16_t beyond = 0;
            len[8] = 0;
            for (int32_t k = 0; k < 0x18; k++) {
                wx += step[PTR32_OFF((wy & 1) * 2 + d * 4)];
                wy = (uint32_t)((int32_t)wy + step[PTR32_OFF((wy & 1) * 2 + d * 4 + 1)]);
                if (wx < 0 || wx >= I(int32_t, 0x1a9c) || (int32_t)wy < 0 || (int32_t)wy >= I(int32_t, 0x1a98))
                    continue;
                uint32_t g = IP(uint32_t *, 0x1934)[(wy << (I(uint8_t, 0x1aa0) & 0x1f)) + wx];
                len[8]++;
                uint32_t tile = IP(uint32_t *, 0x1904)[(wy << (I(uint8_t, 0x1aa0) & 0x1f)) + wx] & 0x7fff;
                uint32_t who = g >> 16 & 0xfff;
                int in_way = (g >> 12 & 1) || (g >> 13 & 1) ||
                             (who && IPA(uint8_t *, ISO_UNITS, who) && P(int32_t, IPA(uint8_t *, ISO_UNITS, who), 0x10) > 0x3f);
                if (!(g & 1)) {
                    if (!water) {
                        dry_first = 1;
                    } else if (!(g >> 1 & 1) && !(g >> 2 & 1) && !(g >> 3 & 1) && !(g >> 12 & 1) && !(g >> 13 & 1) &&
                               !(g >> 14 & 1) && !(g >> 15 & 1)) {
                        beyond++;
                        if (len[d] < len[8])
                            len[d] = len[8];
                        if (beyond > 2)
                            break;
                    } else {
                        str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x1015bc50));
                        status_text((const char *)(g_iso + 0xdea), 0);
                        if (in_way)
                            wall = 1;
                    }
                } else {
                    if (tile_takes_no_marks((int32_t)tile)) {
                        water = 1;
                        beyond = 0;
                    }
                    if (in_way)
                        wall = 1;
                }
            }
            if (!water || dry_first || beyond < 3) {
                open[d] = 0;
            } else if (wall) {
                open[d] = 0;
                blocked = 1;
            }
        }
#undef FOOT
    int found = 0;
    for (int32_t k = 7; k >= 0; k--)
        if (open[k]) {
            found = 1;
            *dir = k;
            break;
        }
    if (!found) {
        *dir = -1;
        status_text((const char *)ORIG_PTR(blocked ? 0x1015bc6c : 0x1015bc80), 0);
        return 0;
    }
    if (power) {
        if (!in_reach) {
            IsoHideBeaconDirections(iso);
            status_text((const char *)ORIG_PTR(0x1015bc9c), 0);
            return 0;
        }
        if (!G(int32_t, 0x10118030))
            in_reach = power_reach_x(rx, ry, pl, (int)type, 0, 1);
        if (!in_reach) {
            IsoHideBeaconDirections(iso);
            status_text((const char *)ORIG_PTR(0x1015bcbc), 0);
            return 0;
        }
    }
    if (I(uint32_t, 0x1b65) == player)
        status_text(0, 0);
    return len[*dir];
}
