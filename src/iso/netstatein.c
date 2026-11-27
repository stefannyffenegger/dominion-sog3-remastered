/* The game logic, 0x1003d10b-0x1003dc38: in a network game, a unit's state arriving
 * (net_send_unit_state), and a unit letting go of what it held (0xc3f). */
#include "iso_core.h"
#include "netflags.h"
#include "netstatein.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define fn_100ee418 ORIG(void(__cdecl *)(uint32_t), 0x100ee418)
#define fn_100ee5e3 ORIG(void(__cdecl *)(uint32_t, int32_t), 0x100ee5e3)
#define fn_100ee92a ORIG(uint16_t(__cdecl *)(uint32_t), 0x100ee92a)
#define fn_100ee870 ORIG(int32_t(__cdecl *)(uint32_t), 0x100ee870)
#define unit_anim_start ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int), 0x100f365b)
#define power_unit_counts ORIG(int(__cdecl *)(uint8_t *), 0x10003b00)
#define power_grid_sum ORIG(void(__cdecl *)(uint32_t), 0x10002bc1)
#define health_bar ORIG(void(__cdecl *)(uint32_t, int32_t), 0x1004ebe6)
#define unit_max_health ORIG(int(__cdecl *)(uint8_t *, int), 0x100a23e0)
#define health_hurt ORIG(int(__cdecl *)(uint8_t *, int), 0x100a24d0)
#define health_badly_hurt ORIG(int(__cdecl *)(uint8_t *, int), 0x100a2550)
#define structure_show ORIG(int32_t(__cdecl *)(uint32_t, int32_t), 0x100ed2ba)
#define unit_effects_clear ORIG(int32_t(__cdecl *)(uint32_t), 0x1006d516)
#define unit_set_target ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x100dcabd)
#define unit_set_state ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x1009ce9f)
#define unit_set_action ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int), 0x1009cf5b)
#define MSG_RELEASE 0xc3f

/* 0x1003d10b: a unit's health and flag bits 0-1 (10 bytes: time, id, bit 0, bit 1,
 * health). A non-structure takes the health, its health bar and selection state (2).
 * A structure (kinds 0x40-0x9f) not in a busy state (orders 0x14, 0x16, 'L', 'O', state
 * 0x1a) also switches on or off with bit 0 (classes 0x88-0x9f through 0x100ee5e3, the
 * others 0x100ee418; switching off restarts its animation), and its damage look (order 1-3)
 * follows the health. 0 for a unit gone, dead or busy */
uint32_t __cdecl net_receive_unit_state(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    uint16_t id = P(uint16_t, m, 4);
    uint8_t on = P(uint8_t, m, 6);
    uint8_t *u = iso_unit(id);
    if (!u || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    if (P(int32_t, u, U_ID_TYPE) < 0x40 || P(int32_t, u, U_ID_TYPE) > 0x9f) {
        P(uint16_t, u, 0xd6) = P(uint16_t, m, 8);
        if ((int16_t)unit_max_health(u, 0) <= P(int16_t, u, 0xd6))
            P(uint32_t, u, U_FLAGS) &= ~4u;
        health_bar(P(uint16_t, u, 0x1cb), 1);
        P(uint8_t, u, 0x2d) = 2;
        return 1;
    }
    uint8_t o = P(uint8_t, u, 0x148), a = P(uint8_t, u, 0x147);
    if (P(uint8_t, u, 0x196) == 0x1a || o == 0x14 || a == 0x14 || o == 0x16 || a == 0x16 || o == 'L' || o == 'O' ||
        a == 'L')
        return 0;
    P(uint16_t, u, 0xd6) = P(uint16_t, m, 8);
    int32_t cls = P(int32_t, u, U_CLASS);
    if (on && !(P(uint8_t, u, U_FLAGS) & 1)) {
        if (cls >= 0x88 && cls <= 0x9f)
            fn_100ee5e3(id, 1);
        else
            fn_100ee418(id);
    }
    if (!on && (P(uint8_t, u, U_FLAGS) & 1))
        unit_anim_start(id, P(uint32_t, u, U_FLAGS) >> 1 & 1, 0, 1);
    P(uint32_t, u, U_FLAGS) = (P(uint32_t, u, U_FLAGS) & ~1u) | (on & 1);
    P(uint32_t, u, U_FLAGS) = (P(uint32_t, u, U_FLAGS) & ~2u) | (uint32_t)(P(uint8_t, m, 7) & 1) << 1;
    cls = P(int32_t, u, U_CLASS);
    if (cls >= 0x88 && cls <= 0x9f && !(P(uint8_t, u, U_FLAGS) & 1) && power_unit_counts(u)) {
        uint16_t k = fn_100ee92a(id);
        if (fn_100ee870(k))
            fn_100ee5e3(k, 1);
    }
    health_bar(P(uint16_t, u, 0x1cb), 1);
    P(uint8_t, u, 0x2d) = 2;
    if ((int16_t)unit_max_health(u, 0) <= P(int16_t, u, 0xd6)) {
        P(uint32_t, u, U_FLAGS) &= ~4u;
        if (P(int32_t, u, U_CLASS) == 0x80)
            power_grid_sum(P(uint8_t, u, U_PLAYER));
        unit_anim_start(id, P(uint32_t, u, U_FLAGS) >> 1 & 1, 0, 1);
    }
    if ((int16_t)health_hurt(u, 0) < P(int16_t, u, 0xd6)) {
        if (P(uint8_t, u, 0x148) != 1)
            structure_show(id, 0);
        unit_effects_clear(id);
        P(uint8_t, u, 0x148) = 1;
    } else if ((int16_t)health_badly_hurt(u, 0) < P(int16_t, u, 0xd6)) {
        P(uint8_t, u, 0x148) = 2;
    } else {
        P(uint8_t, u, 0x148) = 3;
    }
    return 1;
}

/* 0x1003da6d: unit `id` let go (0xc3f: now plus the network delay, the id) */
void __cdecl net_send_release(uint16_t id)
{
#pragma pack(push, 1)
    struct {
        uint32_t time;
        uint16_t id;
    } m;
#pragma pack(pop)
    _Static_assert(sizeof m == 6, "message size");
    m.id = id;
    m.time = I(uint32_t, 0x17dd) + (uint32_t)net_delay();
    dp_send(I(uint32_t, 0x1816), 0, 1, MSG_RELEASE, &m, sizeof m);
}

/* 0x1003dadd: a unit let go: it and the unit it held (+0x17d, when that one points back
 * through +0x9a) drop the link; it clears its target and +0x18b and goes to state and
 * action 0xf. 0 for a unit gone or dead */
uint32_t __cdecl net_receive_release(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    uint16_t id = P(uint16_t, m, 4);
    uint8_t *u = iso_unit(id);
    if (!u || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    uint16_t held = P(uint16_t, u, 0x17d);
    if (held && iso_unit(held) && P(int16_t, iso_unit(held), 0x9a) == (int16_t)id)
        P(uint16_t, iso_unit(held), 0x9a) = 0;
    P(uint16_t, u, 0x9a) = 0;
    unit_set_target(id, 0);
    P(uint16_t, u, 0x18b) = 0;
    unit_set_state(id, 0xf);
    unit_set_action(id, 0xf, 1, 0);
    return 1;
}
