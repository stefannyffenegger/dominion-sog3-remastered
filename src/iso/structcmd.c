/* The game logic, 0x1005ae71-0x1005b314: the sell, repair and upgrade commands on one of the
 * player's structures (types 0x40 on). The structure's flags at +0x3e: bit 0 repairing,
 * bit 1 automatic repair, bit 2 damaged, bit 8 upgrading, bit 12 virused. */
#include "iso_core.h"
#include "structcmd.h"
#include "netrequest.h"
#include "status.h"
#include "intfwave.h"
#include "sector.h"
#include "netsellin.h"
#include "playerinfo.h"
#include "power.h"
#include "netupgrade.h"

#define debug_print ORIG(int32_t(__cdecl *)(int32_t, const char *, ...), 0x10095e98)
#define wall_repair ORIG(void(__cdecl *)(uint32_t, int32_t), 0x100ee5e3)
#define repair_start ORIG(void(__cdecl *)(uint32_t), 0x100ee418)
#define wall_auto_repair ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x100eea00)
#define unit_anim_start ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int), 0x100f365b)
#define can_upgrade ORIG(int(__cdecl *)(char, uint8_t), 0x100a60bb)

#define UNIT(id) I(uint8_t **, 0xd656)[(id) & 0xffff]
#define FLAGS(u) P(uint32_t, u, U_FLAGS)
#define REPAIRING(u) (FLAGS(u) & 1)
#define AUTO(u) (FLAGS(u) >> 1 & 1)
#define LOCAL I(int32_t, 0x1b65)
#define IS_WALL(u) (P(int32_t, u, U_CLASS) >= 0x88 && P(int32_t, u, U_CLASS) < 0xa0)

/* 0x1005ae71: sell structure `id` (a second argument some callers pass is not read). Not
 * while a sale is under way, nor for one that is not a structure or has no health; a
 * virused one only says so. Otherwise 0x1004315b's result */
int __cdecl struct_sell(uint32_t id)
{
    uint8_t *u = UNIT(id);
    if (net_sale_pending(id))
        return 0;
    if (P(int32_t, u, U_ID_TYPE) < 0x40 || P(int16_t, u, 0xd6) < 1)
        return 0;
    if (FLAGS(u) >> 12 & 1) {
        status_text((const char *)ORIG_PTR(0x1013efb0), 2000); /* "Virused structures cannot be sold" */
        player_announce((uint32_t)LOCAL, 0x4a, 1);
        return 0;
    }
    return (int)mark_for_sale(g_iso, id & 0xffff);
}

/* 0x1005af3f: structure `id`'s repairing (bit 0) and automatic repair (bit 1) flags; in a
 * network game a local unit's new state goes out */
void __cdecl struct_set_repair(uint32_t id, uint32_t on, uint32_t automatic)
{
    uint8_t *u = UNIT(id);
    debug_print(0x12, (const char *)ORIG_PTR(0x1013efd4), id & 0xffff, on, automatic);
    if (net_sale_pending(id))
        return;
    FLAGS(u) = (FLAGS(u) & ~1u) | (on & 1);
    FLAGS(u) = (FLAGS(u) & ~2u) | (automatic & 1) * 2;
    if (I(int32_t, 0x175) && unit_is_local(id))
        net_send_unit_state((uint16_t)id);
}

/* 0x1005b007: the repair command on structure `id` (classes 0x40-0x9f); `quiet` (from the
 * button bar) leaves out some announcements. With the automatic repair setting (iso+0xd797)
 * and not quiet, it toggles automatic repair, repairing when that is now on and the
 * structure is damaged and powered; otherwise walls (classes 0x88-0x9f) start their repair
 * and others toggle repairing. Then a structure repairing that is damaged starts its repair
 * (0x100ee418) or, when not damaged, stops; one not repairing but damaged restarts its
 * animation */
void __cdecl struct_repair(uint32_t id, int32_t quiet)
{
    uint8_t *u = UNIT(id);
    debug_print(0x12, (const char *)ORIG_PTR(0x1013eff4), id & 0xffff, quiet);
    if (net_sale_pending(id) || P(int32_t, u, U_CLASS) <= 0x3f || P(int32_t, u, U_CLASS) >= 0xa0)
        return;
    if (!I(int32_t, 0xd797) || quiet) {
        if (IS_WALL(u)) {
            wall_repair(id, 0);
            if (!quiet)
                player_announce((uint32_t)LOCAL, 0x22, 1);
            return;
        }
        struct_set_repair(id, REPAIRING(u) ^ 1, AUTO(u));
    } else {
        FLAGS(u) = (AUTO(u) ^ 1) * 2 | (FLAGS(u) & ~2u);
        player_announce((uint32_t)LOCAL, AUTO(u) ? 0x37 : 0x56, 1);
        if (!AUTO(u) || (int16_t)unit_max_health(u, 0) <= P(int16_t, u, 0xd6) || !power_unit_counts(u))
            struct_set_repair(id, 0, AUTO(u));
        else
            struct_set_repair(id, 1, AUTO(u));
        if (IS_WALL(u))
            wall_auto_repair(id, AUTO(u));
    }
    if (!(P(uint8_t, u, U_FLAGS) & 1)) {
        if (FLAGS(u) >> 2 & 1)
            unit_anim_start(id & 0xffff, AUTO(u), 0, 1);
    } else {
        if (P(int16_t, u, 0xd6) < (int16_t)unit_max_health(u, 0) && !AUTO(u) && !quiet)
            player_announce((uint32_t)LOCAL, 0x22, 1);
        if (!(FLAGS(u) >> 2 & 1))
            struct_set_repair(id, 0, AUTO(u));
        else
            repair_start(id);
    }
}

/* 0x1005b314: upgrade structure `id` (a second argument some callers pass is not read): one
 * not being sold or upgraded, of level 1 (+0x30), whose type has an upgrade (table
 * iso+0x1980) that this player may build (0x100a60bb). Otherwise 0 */
int __cdecl struct_upgrade(uint32_t id)
{
    uint8_t *u = UNIT(id);
    if (net_sale_pending(id) || P(int32_t, u, U_ID_TYPE) <= 0x3f || (FLAGS(u) >> 8 & 1) || P(uint8_t, u, 0x30) != 1)
        return 0;
    uint8_t *t = I(uint8_t *, 0x1980);
    if (P(int32_t, *(uint8_t **)t, P(int32_t, t, 0x2c) * (P(int32_t, u, U_ID_TYPE) - 0x40) * 4) == -1)
        return 0;
    if (!can_upgrade((char)P(int32_t, u, U_CLASS), (uint8_t)LOCAL))
        return 0;
    return (int)net_send_upgrade(id);
}
