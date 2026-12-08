/* The game logic, 0x100ed918-0x100ee418: a structure being built up. */
#include "iso_core.h"
#include "buildinfo.h"
#include "intfwave.h"
#include "objects.h"
#include "playerinfo.h"
#include "power.h"
#include "sound.h"
#include "structshow.h"
#include "unitcolor.h"
#include "structbuild.h"

#define HSL IP(void *, 0x181e)
#define PL(u, off) I(uint32_t, P(uint8_t, u, 0x14) * ISO_PLAYER_SIZE + (off))
/* row `r` of a game table (+0x18ec economy, +0x1930 objects, +0x1980 kinds) */
#define ROW(tab, r) (PP(uint32_t *, IP(uint8_t *, tab), 0) + P(int32_t, IP(uint8_t *, tab), 0x2c) * (r))
#define OBJ_RES(o) P(uint32_t, IP(uint8_t *, 0x192c), (o) * 0x12)
#define OBJ_KIND(o) P(uint16_t, IP(uint8_t *, 0x192c), (o) * 0x12 + 8)
#define MSG(a) ((const uint32_t *)ORIG_PTR(a))

static uint8_t *sprite_of(uint32_t obj) { return (uint8_t *)PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), OBJ_RES(obj)), 1); }

/* the structure's finished look: object kind+1 of its build object at its place, one level
 * above that, coloured for its player in a network game (not type 0x5c) */
static uint8_t *finished_object(uint8_t *u, uint32_t build)
{
    int32_t kind = OBJ_KIND(build) + 1;
    P(uint32_t, u, 0x24) = (uint32_t)IsoAddObjectC(g_iso, kind, P(int16_t, u, 0x52), P(int16_t, u, 0x54), ROW(0x1930, kind)[3],
                                                   P(int32_t, u, 0xc), -1);
    uint8_t *s = sprite_of(P(uint32_t, u, 0x24));
    if (!s)
        return 0;
    SpriteSetLevel(HSL, s, P(int32_t, s, 0x98) + 1);
    SpriteSetProcessMsgs(HSL, s, 1);
    if (I(int32_t, 0x175) && P(int32_t, u, 0x10) != 0x5c)
        sprite_color_set((uint32_t)(uintptr_t)s, PL(u, 0x1ba2), P(int32_t, u, 0xc), 1, (int32_t)PL(u, 0x1ba2));
    return s;
}

/* 0x100ed918: structure `id` starts being built. Its player must have the two costs of
 * its kind (+0x18ec +0x28 against +0x1b97, +0x2c against +0x1b9b), unless the map is
 * being set up (+0x17f5 1); else the local player hears which is missing (0x24, 0x23)
 * and the result is 0. In play (+0x17f5 4) the player hears 0x20, the structure speaks
 * (10) and both costs are paid. It is marked as building (+0x3e bit 8) and gets its
 * build object (0xaa + 2 * its side +0x16) at +0x20, coloured in a network game; in play
 * with +0x154 the local player's first (+0x1b69 1) sets +0xd696 and its build level goes
 * to 2. While the map is set up it is finished at once: the build object shows frame 7,
 * the finished object is added (`finished_object`) with its overlay, and it is complete
 * (+0x30 2, bit 8 cleared, healed, and a power plant (type 0x80) counts in its player's
 * power). Its step time (+0x167) starts now (+0x17dd). 1, or 0 when the finished object
 * has no sprite */
int32_t __cdecl structure_build_start(uint32_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    uint32_t cost1 = ROW(0x18ec, P(int32_t, u, 0xc))[10], cost2 = ROW(0x18ec, P(int32_t, u, 0xc))[11];
    uint32_t owner = P(uint8_t, u, 0x14);
    if ((PL(u, 0x1b97) < cost1 || PL(u, 0x1b9b) < cost2) && I(int32_t, 0x17f5) != 1) {
        if (owner == I(uint32_t, 0x1b65) && PL(u, 0x1b97) < cost1)
            player_announce(owner, 0x24, 1);
        if (owner == I(uint32_t, 0x1b65) && PL(u, 0x1b9b) < cost2)
            player_announce(owner, 0x23, 1);
        return 0;
    }
    if (I(int32_t, 0x17f5) == 4) {
        player_announce(owner, 0x20, 1);
        unit_voice(u, 10, 0, 0);
        PL(u, 0x1b97) -= cost1;
        PL(u, 0x1b9b) -= cost2;
    }
    P(uint32_t, u, 0x3e) |= 0x100;
    int32_t kind = P(uint8_t, u, 0x16) * 2 + 0xaa;
    P(uint32_t, u, 0x20) = (uint32_t)IsoAddObjectC(g_iso, kind, P(int16_t, u, 0x52), P(int16_t, u, 0x54), ROW(0x1930, kind)[3],
                                                   P(int32_t, u, 0xc), -1);
    uint8_t *s = sprite_of(P(uint32_t, u, 0x20));
    SpriteSetProcessMsgs(HSL, s, 1);
    if (I(int32_t, 0x175) && P(int32_t, u, 0x10) != 0x5c)
        unit_color_change(g_iso, id & 0xffff, PL(u, 0x1ba2), I(uint8_t, P(uint8_t, u, 0x14) * ISO_PLAYER_SIZE + 0x1b9f));
    if (I(int32_t, 0x154) && I(int32_t, 0x17f5) == 4) {
        if (P(uint8_t, u, 0x14) == I(uint32_t, 0x1b65) && PL(u, 0x1b69) == 1)
            I(uint8_t, 0xd696) = 1;
        build_level_update(P(uint32_t, u, 0x10), P(uint8_t, u, 0x14), 2, 0);
    }
    if (I(int32_t, 0x17f5) == 1) {
        G(uint32_t, 0x101572c4) = 7;
        G(uint32_t, 0x101572c8) = 7;
        G(uint32_t, 0x101572cc) = 0;
        SpriteSendMessage(HSL, s, 4, MSG(0x101572c0));
        if (!finished_object(u, P(uint32_t, u, 0x20)))
            return 0;
        structure_overlay(id, 1);
        P(uint8_t, u, 0x30) = 2;
        P(uint32_t, u, 0x3e) &= 0xfffffeff;
        unit_heal(u);
        if (P(int32_t, u, 0x10) == 0x80)
            power_grid_sum(P(uint8_t, u, 0x14));
    }
    P(uint32_t, u, 0x167) = I(uint32_t, 0x17dd);
    return 1;
}

/* 0x100ee01c: one step of structure `id` being built, once its kind's step time
 * (+0x32/+0xac) has passed since the last (+0x167): its build object (+0x20) shows the
 * next frame. At frame 7 the finished object is added (`finished_object`); with a sprite,
 * in play (+0x11c) it plays from its first frame to its kind's last (+0x1930 +4/+8) at the
 * speed of the structure's kind (+0x1980 +8 by type - 0x40), and the structure is complete
 * (+0x30 2, bit 8 cleared, its player's power counted again, healed). The step time is
 * taken unless the build object or the finished object has no sprite. */
void __cdecl structure_build_step(uint32_t id)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    if (P(uint32_t, PP(uint8_t *, u, 0x32), 0xac) + P(uint32_t, u, 0x167) >= I(uint32_t, 0x17dd))
        return;
    uint32_t build = P(uint32_t, u, 0x20);
    uint8_t *s = sprite_of(build);
    if (!s) {
        DebugStr((const char *)ORIG_PTR(0x1015b958), build);
        return;
    }
    int32_t frame = P(int32_t, s, 0x74) + 1;
    G(int32_t, 0x101572c4) = frame;
    G(int32_t, 0x101572c8) = frame;
    G(uint32_t, 0x101572cc) = 0;
    SpriteSendMessage(HSL, s, 4, MSG(0x101572c0));
    if (frame == 7) {
        int32_t kind = OBJ_KIND(build) + 1;
        s = finished_object(u, build);
        if (!s)
            return;
        if (I(int32_t, 0x11c)) {
            SpriteEmptyQueue(HSL, s);
            SpriteSendMessage(HSL, s, 1, MSG(0x10157334));
            G(uint32_t, 0x101572c4) = 0;
            G(uint32_t, 0x101572c8) = ROW(0x1930, kind)[1] - 1;
            G(uint32_t, 0x101572cc) = ROW(0x1930, kind)[2];
            SpritePostMessage(HSL, s, 4, MSG(0x101572c0));
            SpritePostMessage(HSL, s, 1, MSG(0x10157324));
            G(uint32_t, 0x1015734c) = ROW(0x1980, P(int32_t, u, 0xc) - 0x40)[2];
            SpritePostMessage(HSL, s, 2, MSG(0x10157348));
            SpritePostMessage(HSL, s, 4, MSG(0x10157338));
        }
        P(uint8_t, u, 0x30) = 2;
        P(uint32_t, u, 0x3e) &= 0xfffffeff;
        power_grid_sum(P(uint8_t, u, 0x14));
        unit_heal(u);
    }
    P(uint32_t, u, 0x167) = I(uint32_t, 0x17dd);
}
