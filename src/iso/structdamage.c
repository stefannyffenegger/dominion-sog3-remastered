/* The game logic, 0x100eb610-0x100ebb44: a structure blowing up, and its damage look
 * (+0x148: 1 sound, 2 damaged, 3 badly damaged). */
#include "iso_core.h"
#include "repairicon.h"
#include "sound.h"
#include "weapons.h"
#include "view.h"
#include "playerinfo.h"
#include "healthbar.h"
#include "structcmd.h"
#include "power.h"
#include "structshow.h"
#include "debugtime.h"
#include "structdamage.h"

#define crt_rand ORIG(int32_t(__cdecl *)(void), 0x100f4d80)
#define MSG ((uint32_t *)ORIG_PTR(0x101572c0))

/* 0x100eb610, "ISO_BlowUpBuilding": structure `id` blows up: its explosion sound, the
 * type's explosion (+0x68 cel, +0x6c frames, flipped at random) at its place above it
 * (+0xba), and, unless it is a bridge, the view shakes by its size and health. 1 */
int32_t __cdecl structure_blow_up(uint16_t id)
{
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
    DebugStr((const char *)ORIG_PTR(0x1015b77c), id);
    unit_voice(u, 2, 0, 0);
    int32_t slot = (int32_t)effect_slot_take(0, 0);
    if (slot >= 0 && slot < (int32_t)I(uint16_t, 0xd6e7)) {
        int32_t flip = crt_rand() % 2;
        effect_start(P(void *, I(uint8_t *, 0xd6e9) + 6 + slot * 0xe, 0), P(uint16_t, u, 0xba) + P(int16_t, u, 0x66),
                     P(int16_t, u, 0x52), P(int16_t, u, 0x54), P(uint32_t, P(uint8_t *, u, 0x32), 0x68),
                     P(int32_t, P(uint8_t *, u, 0x32), 0x6c), flip, 0, 0, 0x18, 0);
    }
    if (P(int32_t, u, 0x10) < 0x88 || P(int32_t, u, 0x10) > 0x9f) {
        RECT r;
        SpriteGetBounds(I(void *, 0x181e), P(void *, u, 4), &r);
        int32_t health = (int16_t)unit_max_health(u, 0);
        view_shake(((r.right - r.left) + (r.bottom - r.top)) / 0x18, health / 0xfa);
    }
    return 1;
}

/* 0x100eb80a: structure `id` was hit: unless it is in an attack, open or closing pose
 * (0x14, 0x16, 0x4c, 0x4f), its health bar shows it (the local player's alarm, iso+0xd696,
 * goes off). At full health its repair ends (+0x3e bits 2 and, without bit 1, 15 cleared;
 * a power plant recounts its grid). Then its look: above the first share
 * (`unit_health_share`) it is sound (1; when it was not, an upgraded one's extra object +0x20
 * goes back to frame 7 and a structure with +0x42 or of type 0x50 is shown again; its
 * effects are cleared), above the second (`unit_health_share_98`) damaged (2), else badly
 * damaged (3) */
void __cdecl structure_damaged(uint32_t id)
{
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id & 0xffff];
    uint8_t a = P(uint8_t, u, 0x147), b = P(uint8_t, u, 0x148);
    if (b == 0x14 || a == 0x14 || b == 0x16 || a == 0x16 || b == 0x4c || b == 0x4f || a == 0x4c)
        return;
    unit_health_bar(id, 1);
    if (P(uint8_t, u, 0x14) == I(uint32_t, 0x1b65))
        I(uint8_t, 0xd696) = 1;
    if ((int16_t)unit_max_health(u, 0) <= P(int16_t, u, 0xd6)) {
        P(int16_t, u, 0xd6) = (int16_t)unit_max_health(u, 0);
        struct_set_repair(id, 0, P(uint32_t, u, 0x3e) >> 1 & 1);
        P(uint32_t, u, 0x3e) &= 0xfffffffb;
        if (!(P(uint32_t, u, 0x3e) >> 1 & 1))
            P(uint32_t, u, 0x3e) &= 0xffff7fff;
        if (P(int32_t, u, 0x10) == 0x80)
            power_grid_sum(P(uint8_t, u, 0x14));
        repair_icon_set((uint16_t)id, P(uint32_t, u, 0x3e) >> 1 & 1, 0, 1);
        iso_debug_print();
    }
    if ((int16_t)unit_health_share(u, 0) < P(int16_t, u, 0xd6)) {
        if (P(uint8_t, u, 0x148) != 1) {
            if (P(uint8_t, u, 0x30) > 1 && P(int32_t, u, 0x20) != -1) {
                void *s = ((void **)RtGetResource(I(void *, ISO_APP), P(uint32_t, I(uint8_t *, 0x192c), P(int32_t, u, 0x20) * 0x12)))[1];
                if (s) {
                    MSG[1] = 7;
                    MSG[2] = 7;
                    MSG[3] = 0;
                    SpritePostMessage(I(void *, 0x181e), s, 4, MSG);
                }
            }
            if (P(int16_t, u, 0x42) || P(int32_t, u, 0x10) == 0x50)
                structure_show(id, 0);
        }
        unit_effects_clear((uint16_t)id);
        P(uint8_t, u, 0x148) = 1;
    } else if ((int16_t)unit_health_share_98(u, 0) < P(int16_t, u, 0xd6)) {
        P(uint8_t, u, 0x148) = 2;
    } else {
        P(uint8_t, u, 0x148) = 3;
    }
    if (P(uint8_t, u, 0x2d) == 1)
        P(uint8_t, u, 0x2d) = 2;
}
