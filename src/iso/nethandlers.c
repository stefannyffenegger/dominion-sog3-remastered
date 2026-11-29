/* The game logic: receivers of network messages, reached through netreceive.c's table
 * (each takes the game state, the sender and the message, and returns 1 when handled).
 * Their addresses are spread over 0x1003194c-0x10042a26. Not reached by a test. */
#include "iso_core.h"
#include "walls.h"
#include "objects.h"
#include "commands.h"
#include "engineexp.h"
#include "netids.h"
#include "unitorder.h"
#include "unitboard.h"
#include "unitsettarget.h"
#include "netchat.h"
#include "netsmall.h"
#include "status.h"
#include "intfwave.h"
#include "vehcargo.h"
#include "combat.h"
#include "netbatch.h"
#include "vecscore.h"
#include "weapons.h"
#include "status.h"
#include "playerset.h"
#include "buildqueue.h"
#include "buildtick.h"
#include "power.h"
#include "screen.h"
#include "boarded.h"
#include "netkill.h"
#include "pathadvance.h"
#include "pathnodes.h"
#include "pathlink.h"
#include "unitfollow.h"
#include "nethandlers.h"

#define wall_unlink ORIG(void(__cdecl *)(uint32_t, uint32_t), 0x1007a27b)
#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define fn_1006a48d ORIG(void(__cdecl *)(uint32_t), 0x1006a48d)
#define fn_1006a8f9 ORIG(void(__cdecl *)(uint32_t, uint32_t, int16_t, int16_t), 0x1006a8f9)
#define unit_change_player ORIG(void(__cdecl *)(uint32_t, int32_t, int), 0x10058bf5)
#define fn_100bcd2f ORIG(void(__cdecl *)(uint8_t, uint32_t), 0x100bcd2f)
#define fn_100c6bd6 ORIG(void(__cdecl *)(uint32_t, int32_t), 0x100c6bd6)
#define aircraft_halt ORIG(void(__cdecl *)(uint32_t), 0x1008a1e1)
#define fn_100bdd54 ORIG(void(__cdecl *)(uint32_t, int8_t), 0x100bdd54)
#define net_delay_ticks ORIG(int32_t(__cdecl *)(void), 0x1003f390)
#define change_colour ORIG(void(__cdecl *)(uint8_t *, uint32_t, int32_t), 0x100b18a7) /* in-game colour change */
#define fn_10091400 ORIG(void(__cdecl *)(uint32_t), 0x10091400)
#define fn_100b1e8d ORIG(void(__cdecl *)(void), 0x100b1e8d)
#define player_scored ORIG(void(__cdecl *)(uint32_t), 0x1007f73e)
#define fn_100a2b0a ORIG(void(__cdecl *)(uint8_t, uint8_t), 0x100a2b0a)
#define CS_NET ((LPCRITICAL_SECTION)ORIG_PTR(0x1017bc28))
#define NETF(p) I(uint16_t, (p) * ISO_PLAYER_SIZE + 0x2fc7)
#define ALLIES(p) I(uint8_t, (p) * ISO_PLAYER_SIZE + 0x1ba0)
#define OFFERS(p) I(uint8_t, (p) * ISO_PLAYER_SIZE + 0x1ba1)
#define aircraft_send ORIG(void(__cdecl *)(uint32_t, int32_t *, int32_t *, uint32_t, int32_t), 0x10089669)
/* an id from the message with the message pointer's upper half above it, as the original
 * passes it */
#define HI_ID(m, off) (((uint32_t)(uintptr_t)(m) & 0xffff0000) | P(uint16_t, m, off))

/* 0x1003194c (0xbbe): +0x138, +0xd8ec and +0xd89b from the message. (The original does
 * not set g_iso here.) */
uint32_t __cdecl net_in_bbe(uint8_t *iso, int32_t from, const uint32_t *m)
{
    (void)iso;
    (void)from;
    I(uint32_t, 0x138) = m[0];
    I(uint32_t, 0xd8ec) = m[1];
    I(uint32_t, 0xd89b) = m[2];
    return 1;
}

/* 0x10038869 (0xc26): nothing to do; 0 */
uint32_t __cdecl net_in_c26(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    (void)m;
    g_iso = iso;
    return 0;
}

/* 0x1003b137 (0xc31): a machine that is not the host takes the game speed (+0xd863) and
 * half of it (+0xd897) */
uint32_t __cdecl net_in_speed(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    if (!I(int32_t, 0x148)) {
        I(uint32_t, 0xd863) = P(uint32_t, m, 4);
        I(uint32_t, 0xd897) = P(uint32_t, m, 4) >> 1;
    }
    return 1;
}

/* 0x1003b986 (0xc35, net_send_wall's message): two wall posts are linked, or with how 0
 * unlinked. The original passes the ids with the message pointer's upper half above
 * them. (It does not set g_iso.) */
uint32_t __cdecl net_in_wall(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    (void)from;
    uint32_t hi = (uint32_t)(uintptr_t)m & 0xffff0000;
    uint32_t a = hi | P(uint16_t, m, 4), b = hi | P(uint16_t, m, 6);
    if (!P(int32_t, m, 8))
        wall_unlink(a, b);
    else
        walls_connect(a, b, 1, 1);
    return 1;
}

static uint8_t *unit_of(const uint8_t *m) { return I(uint8_t **, ISO_UNITS)[P(uint16_t, m, 4)]; }

/* a unit that exists and is not dying (+0x112 bit 1) */
static int alive(const uint8_t *u) { return u && !(P(uint8_t, u, 0x112) >> 1 & 1); }

/* 0x1003d6a9 (0xc3d): unit m+4 becomes player `from`'s +0xd6f7 entry. The original's
 * test is inverted: it accepts any unit that exists, and for a missing one it reads
 * through a null pointer (a crash); ours refuses a missing one (0). */
uint32_t __cdecl net_in_c3d(uint8_t *iso, int32_t from, const uint8_t *m)
{
    g_iso = iso;
    if (!unit_of(m))
        return 0;
    I(uint16_t, 0xd6f7 + from * 2) = P(uint16_t, m, 4);
    return 1;
}

/* 0x1003d815 (0xc3e, net_send_main_plant's message): unit m+4 becomes player `from`'s main
 * plant (+0xd6c9 entry), when it exists and is not dying; else 0 */
uint32_t __cdecl net_in_main_plant(uint8_t *iso, int32_t from, const uint8_t *m)
{
    g_iso = iso;
    if (!alive(unit_of(m)))
        return 0;
    I(uint16_t, 0xd6c9 + from * 2) = P(uint16_t, m, 4);
    return 1;
}

/* 0x1003d98d (0xc5f): unit m+4 (existing, not dying) gets +0x3e bit 26 from m+6 bit 0 */
uint32_t __cdecl net_in_c5f(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    uint8_t *u = unit_of(m);
    if (!alive(u))
        return 0;
    P(uint32_t, u, 0x3e) = (P(uint32_t, u, 0x3e) & 0xfbffffff) | (uint32_t)(m[6] & 1) << 26;
    return 1;
}

/* 0x1003def8 (0xc42): 0x1006a48d for unit m+4 (existing, not dying); else 0 */
uint32_t __cdecl net_in_c42(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    if (!alive(unit_of(m)))
        return 0;
    fn_1006a48d(HI_ID(m, 4));
    return 1;
}

/* 0x1003e02d (0xc43): 0x1006a8f9 for units m+4 and m+6 with two values (m+8, m+0xc) */
uint32_t __cdecl net_in_c43(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    if (!alive(unit_of(m)))
        return 0;
    fn_1006a8f9(HI_ID(m, 4), HI_ID(m, 6), (int16_t)P(uint32_t, m, 8), P(int16_t, m, 0xc));
    return 1;
}

/* 0x1003fe1c: with +0x160 the others hear an empty message 0xc48; else 0. (Its arguments
 * are not read.) */
uint32_t __cdecl net_send_c48(uint8_t *iso, int32_t from)
{
    (void)iso;
    (void)from;
    if (!I(int32_t, 0x160))
        return 0;
    return dp_send(I(uint32_t, 0x1816), 0, 1, 0xc48, 0, 0);
}

/* 0x10040162 (0xc4f, not at the host): unit m+4 (existing, not dying) changes to player
 * m+6. (The original does not set g_iso here.) */
uint32_t __cdecl net_in_change_player(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    (void)from;
    if (I(int32_t, 0x148) || !alive(unit_of(m)))
        return 0;
    unit_change_player(HI_ID(m, 4), m[6], 1);
    return 1;
}

/* 0x100404e7 (0xc55, not at the host): map object m+4 is killed (`object_kill`). The
 * original returns whatever that left in eax; ours returns 1. */
uint32_t __cdecl net_in_object_kill(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    if (!I(uint8_t *, 0x192c) || I(int32_t, 0x148))
        return 0;
    object_kill(g_iso, P(uint16_t, m, 4), 0, 0);
    return 1;
}

/* 0x10040430: the host tells the others (0xc55, the tick, the object, a byte) that map
 * object `k` is killed; 0 without objects (+0x192c) or outside a network game's host */
uint32_t __cdecl net_object_kill(uint16_t k, uint8_t how)
{
    if (!I(uint8_t *, 0x192c))
        return 0;
    if (!I(int32_t, 0x175) || !I(int32_t, 0x148))
        return 0;
    uint8_t m[7];
    P(uint32_t, m, 0) = I(uint32_t, 0x17dd);
    P(uint16_t, m, 4) = k;
    m[6] = how;
    return dp_send(I(uint32_t, 0x1816), 0, 1, 0xc55, m, sizeof m);
}

/* 0x10040b7a (0xc59): 0x100c6bd6 for unit m+4 (existing, not dying) with 3, or 2 when
 * m+6 is set */
uint32_t __cdecl net_in_c59(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    (void)from;
    if (!alive(unit_of(m)))
        return 0;
    fn_100c6bd6(HI_ID(m, 4), (m[6] == 0) + 2);
    return 1;
}

/* 0x100412e9 (0xc5e): 0x100bcd2f with m+4 and unit m+5 */
uint32_t __cdecl net_in_c5e(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    (void)from;
    fn_100bcd2f(m[4], HI_ID(m, 5));
    return 1;
}

/* 0x100413b1 (0xc61): unit m+4 gets command m+6 (`unit_command`) */
uint32_t __cdecl net_in_command(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    (void)from;
    unit_command(HI_ID(m, 4), m[6], 0);
    return 1;
}

/* 0x10042902: the others hear that unit `id` halts (0xc66, the tick and the id) */
uint32_t __cdecl net_send_halt(uint16_t id)
{
    uint8_t m[6];
    P(uint32_t, m, 0) = I(uint32_t, 0x17dd);
    P(uint16_t, m, 4) = id;
    return dp_send(I(uint32_t, 0x1816), 0, 1, 0xc66, m, sizeof m);
}

/* 0x1004296a (0xc67): an aircraft m+4 that exists halts */
uint32_t __cdecl net_in_halt(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    (void)from;
    if (P(uint16_t, m, 4) && unit_of(m))
        aircraft_halt(HI_ID(m, 4));
    return 1;
}

/* 0x1003845d (0xc4b, net_send_build's message): the ids sent along are kept for the new
 * units (`net_take_ids`), and the structure or bridge is added (`IsoAddUnitC`: player,
 * kind, a3, place, facing, time, placed). The new unit's id (16 bits) */
uint32_t __cdecl net_in_build(uint8_t *iso, int32_t from, uint8_t *m)
{
    (void)from;
    net_take_ids((uint16_t *)(m + 0x18), m + 0x13, 0);
    return IsoAddUnitC(iso, P(uint32_t, m, 8), m[0xc], m[0xd], P(int16_t, m, 0xe), (uint32_t)(int32_t)P(int16_t, m, 0x10),
                       m[0x12], P(int32_t, m, 0), 0, P(uint32_t, m, 0x14)) &
           0xffff;
}

/* 0x1003f864 (0xc80, net_send_ally_offer's message): player m+4 offers player m+5 an
 * alliance (m+5's pending offers +0x1ba1); when that is the local player, +0x1c keeps who
 * offered and +0x20 a time 0xa0 ticks ahead, for the offer on screen */
uint32_t __cdecl net_in_ally_offer(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    (void)from;
    I(uint8_t, m[5] * ISO_PLAYER_SIZE + 0x1ba1) |= (uint8_t)(1u << (m[4] & 0x1f));
    if (m[5] == I(uint32_t, 0x1b65)) {
        I(uint32_t, 0x1c) = m[4];
        I(int32_t, 0x20) = I(int32_t, 0x17dd) + 0xa0;
    }
    return 1;
}

/* 0x10040639 (0xc56, net_send_c56's message): aircraft m+4 (existing, not dying) is sent
 * between the two points (0x10089669) with the value m+0 */
uint32_t __cdecl net_in_c56(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    (void)from;
    if (!alive(unit_of(m)))
        return 0;
    int32_t a[2] = {P(int16_t, m, 6), P(int16_t, m, 8)}, b[2] = {P(int16_t, m, 0xa), P(int16_t, m, 0xc)};
    aircraft_send(HI_ID(m, 4), a, b, P(uint32_t, m, 0), 0);
    return 1;
}

/* 0x1003987a (0xc2d, from the sender): away from the host, unit m+4 (existing, not dying)
 * gets +0xf0 = 3; the host answers the sender with the message itself, m+10 set to whether
 * unit m+6 (a full 32-bit index) exists */
uint32_t __cdecl net_in_c2d(int32_t from, uint8_t *m)
{
    if (!I(int32_t, 0x148)) {
        uint8_t *u;
        if (!P(uint16_t, m, 4) || !alive(u = unit_of(m)))
            return 0;
        P(uint8_t, u, 0xf0) = 3;
        return 1;
    }
    P(uint32_t, m, 10) = I(uint8_t **, ISO_UNITS)[P(int32_t, m, 6)] != 0;
    return dp_send(I(uint32_t, 0x1816), (uint32_t)from, 1, 0xc2d, m, 0xe);
}

/* 0x1003dd3f (0xc40, net_send_c40's message): unit m+4 (existing, not dying) takes the
 * sender's place and facing, the order lock m+0xb and 0x100bdd54 with m+0xc */
uint32_t __cdecl net_in_c40(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    uint8_t *u = unit_of(m);
    if (!alive(u))
        return 0;
    P(uint16_t, u, 0x52) = P(uint16_t, m, 6);
    P(uint16_t, u, 0x54) = P(uint16_t, m, 8);
    P(uint8_t, u, 0x79) = m[0xa];
    unit_set_order_lock(HI_ID(m, 4), m[0xb]);
    fn_100bdd54(HI_ID(m, 4), (int8_t)m[0xc]);
    return 1;
}

/* 0x1003e91b (0xc46, at the host): unit m+4 (existing, not dying) leaves carrier m+6 at
 * the place given (`unit_leave_vehicle`, with the time m+0), +0x10e bit 5 clears, and the
 * host passes the message on to everyone as 0xc47 with its time a network delay later */
uint32_t __cdecl net_in_leave_host(uint8_t *iso, int32_t from, uint8_t *m)
{
    (void)from;
    g_iso = iso;
    if (!I(int32_t, 0x175) || !I(int32_t, 0x148))
        return 0;
    uint8_t *u = unit_of(m);
    if (!alive(u))
        return 0;
    unit_leave_vehicle(HI_ID(m, 4), P(uint16_t, m, 6), P(int16_t, m, 8), P(int16_t, m, 0xa), P(uint32_t, m, 0));
    P(uint32_t, u, 0x10e) &= 0xffffffdf;
    P(uint32_t, m, 0) += (uint32_t)net_delay_ticks();
    return dp_send(I(uint32_t, 0x1816), 0, 1, 0xc47, m, 0xc);
}

/* 0x1003ea5c (0xc47, away from the host): +0x10e bit 5 clears and the unit leaves its
 * vehicle as the host said */
uint32_t __cdecl net_in_leave(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    if (!I(int32_t, 0x175) || I(int32_t, 0x148))
        return 0;
    uint8_t *u = unit_of(m);
    if (!alive(u))
        return 0;
    P(uint32_t, u, 0x10e) &= 0xffffffdf;
    return (uint32_t)unit_leave_vehicle(HI_ID(m, 4), P(uint16_t, m, 6), P(int16_t, m, 8), P(int16_t, m, 0xa),
                                        P(uint32_t, m, 0));
}

/* 0x1005797d: player `p`'s units stop attacking (target +0x17d) and being aimed at by
 * (+0x18b) units of `ally` when `p` counts `ally` as an ally (+0x1ba0) */
void __cdecl allies_stop_attacking(uint8_t p, uint8_t ally)
{
    for (int32_t i = 0; i < I(int32_t, 0x1b43); i++) {
        uint16_t id = (uint16_t)I(uint32_t *, 0xd67a)[i];
        uint8_t *u = I(uint8_t **, ISO_UNITS)[id], *t;
        if (!id || !u || P(uint8_t, u, 0x14) != p)
            continue;
        int allied = (1u << (ally & 0x1f)) & ALLIES(p);
        if (P(uint16_t, u, 0x17d) && (t = I(uint8_t **, ISO_UNITS)[P(uint16_t, u, 0x17d)]) && P(uint8_t, t, 0x14) == ally && allied)
            unit_set_target(id, 0);
        if (P(uint16_t, u, 0x18b) && (t = I(uint8_t **, ISO_UNITS)[P(uint16_t, u, 0x18b)]) && P(uint8_t, t, 0x14) == ally && allied)
            P(uint16_t, u, 0x18b) = 0;
    }
}

/* 0x1003f9ca (0xc82, net_send_ally_break's message): players m+4 and m+5 are allies no
 * more, and m+4's offer to m+5 is gone; for the local player m+5, m+4 takes its colour by
 * relation again (0x100b18a7 with -2, when colours show relations, +0xe098 1) and it hears
 * 0x3f. The radar's wells are drawn again. */
uint32_t __cdecl net_in_ally_break(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    uint8_t a = m[4], b = m[5];
    ALLIES(b) &= (uint8_t)~(1u << (a & 0x1f));
    ALLIES(a) &= (uint8_t)~(1u << (b & 0x1f));
    OFFERS(b) &= (uint8_t)~(1u << (a & 0x1f));
    if (b == I(uint32_t, 0x1b65)) {
        if (I(uint8_t, 0xe098) == 1)
            change_colour(iso, a, -2);
        player_announce(I(uint32_t, 0x1b65), 0x3f, 1);
    }
    radar_redraw_wells();
    return 1;
}

/* 0x1003fc25 (0xc84, net_send_ally_accept's message): player m+5 accepts m+4's offer: the
 * offer goes and both are allies; for the local player m+5, 0x10091400 runs and its units stop
 * attacking m+4's (`allies_stop_attacking`),
 * m+4 takes the ally colour
 * (0x100b18a7 with 1, when colours show relations) and it hears 0x3e. The host also
 * runs 0x100b1e8d; the radar's wells are drawn again. */
uint32_t __cdecl net_in_ally_accept(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    uint8_t a = m[4], b = m[5];
    OFFERS(b) &= (uint8_t)~(1u << (a & 0x1f));
    ALLIES(b) |= (uint8_t)(1u << (a & 0x1f));
    ALLIES(a) |= (uint8_t)(1u << (b & 0x1f));
    if (b == I(uint32_t, 0x1b65)) {
        fn_10091400(a);
        allies_stop_attacking(b, a);
        if (I(uint8_t, 0xe098) == 1)
            change_colour(iso, a, 1);
        player_announce(I(uint32_t, 0x1b65), 0x3e, 1);
    }
    if (I(int32_t, 0x148))
        fn_100b1e8d();
    radar_redraw_wells();
    return 1;
}

/* 0x1003ff17 (0xc4e, net_send_c4e's message; the host also calls it directly): at the
 * host, unit m+4 (existing, not dying) with target m+6 (existing) takes the target and
 * blows up (`unit_blast`), the target's health goes into the batch when the unit has
 * any, and the unit dies (animation 0x20), counted once as a loss (+0x3e bit 30) */
uint32_t __cdecl net_in_c4e(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    (void)from;
    if (!I(int32_t, 0x148))
        return 0;
    uint8_t *u = unit_of(m);
    if (!u || !I(uint8_t **, ISO_UNITS)[P(uint16_t, m, 6)] || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    P(uint16_t, u, 0x17d) = P(uint16_t, m, 6);
    unit_blast(HI_ID(m, 4));
    if (P(int16_t, u, 0xd6) > 0)
        net_batch_health(P(uint16_t, m, 6), 0);
    unit_kill(P(uint16_t, m, 4), 0x20, 1, 0);
    if (!(P(uint32_t, u, 0x3e) >> 30 & 1)) {
        score_unit_killed(P(uint32_t, u, 0x10), P(uint8_t, u, 0x14), P(uint8_t, u, 0x14));
        P(uint32_t, u, 0x3e) |= 0x40000000;
    }
    return 1;
}

/* 0x1003bfaf (0xc53, net_send_player_res' message): player m+4's men (+0x1b97) and
 * material (+0x1b9b) are set, added to (the local player hears 0x53 for men, 0x52 for
 * material) or taken away from, then capped at 9999 men and 99999 material. The caps
 * compare unsigned, so a balance taken below 0 becomes the cap. The local player's
 * interface is redrawn (+0xd696). */
uint32_t __cdecl net_in_resources(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    int32_t p = P(int32_t, m, 4);
    uint32_t *men = &I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b97), *mat = &I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b9b);
    int8_t how = (int8_t)m[0x10];
    if (how == 0) {
        *men = P(uint32_t, m, 8);
        *mat = P(uint32_t, m, 0xc);
    } else if (how == 1) {
        *men += P(uint32_t, m, 8);
        *mat += P(uint32_t, m, 0xc);
        if (I(int32_t, 0x1b65) == p) {
            if (P(int32_t, m, 8))
                player_announce(I(uint32_t, 0x1b65), 0x53, 1);
            if (P(int32_t, m, 0xc))
                player_announce(I(uint32_t, 0x1b65), 0x52, 1);
        }
    } else if (how == 2) {
        *men -= P(uint32_t, m, 8);
        *mat -= P(uint32_t, m, 0xc);
    }
    if (*mat > 99999)
        *mat = 99999;
    if (*men > 9999)
        *men = 9999;
    if (I(int32_t, 0x1b65) == p)
        I(uint8_t, 0xd696) = 1;
    return 1;
}

/* 0x10042425 (0xc64, net_send_player_out's message): player m+4 has lost (m+5 0) or won.
 * Other machines than the sender show "has been defeated" or "has won" on the status
 * line. The player is out (+0x2fc7 bits 8 and 4); 0x1007f73e runs for it when it lost, or
 * for every other player when it won. Unless m+6, the game is over for the network
 * (+0x164). The player concerned ends its game (`game_over` with won, m+6); without m+6
 * a local player who is out but not gone ends it as lost. 1 */
uint32_t __cdecl net_in_player_out(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    char text[80];
    uint8_t p = m[4];
    if (I(int32_t, 0x1b65) != from - 1) {
        wsprintfA(text, (const char *)ORIG_PTR(m[5] ? 0x1013998c : 0x101399a0),
                  (const char *)(g_iso + p * ISO_PLAYER_SIZE + 0x1b6d));
        status_text(text, 0);
    }
    I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7) |= 0x100;
    I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7) |= 0x10;
    if (!m[5]) {
        player_scored(p);
    } else {
        for (uint32_t q = 0; (int32_t)q < 8; q++)
            if (p != q)
                player_scored(q);
    }
    if (!m[6])
        I(int32_t, 0x164) = 1;
    uint16_t me = I(uint16_t, I(int32_t, 0x1b65) * ISO_PLAYER_SIZE + 0x2fc7);
    if (p == I(uint32_t, 0x1b65))
        game_over(m[5], m[6]);
    else if (!m[6] && (me >> 8 & 1) && !(me >> 3 & 1))
        game_over(0, m[6]);
    return 1;
}

/* 0x1003f4e6 (0xc4c): a cheat code (m+4) from another player, carried out on this
 * machine for its own local player, unless that one is out (flag bit 8) or gone (bit 3):
 * 0 0x100a2b0a, 1 the build info again, 2 the power switch (0x10118030), 3 instant
 * building (0x10153bd0), 4 every player's +0x1baa to 13, 5 9999 men and 99999 material,
 * 6 the switch 0x1013d6ec (switched on: the fog lifted (`set_fog` 0) and the radar shown; off: fog back
 * (mode 1) and the radar hidden), 10 every
 * power icon (0x1013d6f0), 11 the radar, 12 +0x110, 19 no men or material, 21 the switch
 * 0x1013d6f4; the others do nothing. 0 when the local player is out, else 1 */
uint32_t __cdecl net_in_cheat(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    int32_t me = I(int32_t, 0x1b65);
    uint16_t f = I(uint16_t, me * ISO_PLAYER_SIZE + 0x2fc7);
    if ((f >> 8 & 1) || (f >> 3 & 1))
        return 0;
    switch (P(uint32_t, m, 4)) {
    case 0:
        fn_100a2b0a(0, (uint8_t)me);
        break;
    case 1:
        IsoRecalcBuildInfoC(iso, (uint32_t)me);
        break;
    case 2:
        G(uint32_t, 0x10118030) ^= 1;
        break;
    case 3:
        G(uint32_t, 0x10153bd0) ^= 1;
        break;
    case 4:
        for (int p = 0; p < 8; p++)
            I(uint8_t, p * ISO_PLAYER_SIZE + 0x1baa) = 0xd;
        break;
    case 5:
        IsoSetMenMatC(iso, me, 9999, 99999);
        I(uint8_t, 0xd696) = 1;
        break;
    case 6:
        G(uint32_t, 0x1013d6ec) ^= 1;
        set_fog((uint32_t)me, !G(uint32_t, 0x1013d6ec));
        I(int32_t, 300) = G(uint32_t, 0x1013d6ec) != 0;
        radar_show(I(int32_t, 300));
        break;
    case 10:
        G(uint32_t, 0x1013d6f0) ^= 1;
        power_mark_all(1);
        break;
    case 0xb:
        I(uint32_t, 300) ^= 1;
        radar_show(I(int32_t, 300));
        break;
    case 0xc:
        I(uint32_t, 0x110) ^= 1;
        break;
    case 0x13:
        IsoSetMenMatC(iso, me, 0, 0);
        I(uint8_t, 0xd696) = 1;
        break;
    case 0x15:
        G(uint32_t, 0x1013d6f4) ^= 1;
        break;
    }
    return 1;
}

/* 0x10039eed (0xc4a, net_send_defeat's message): player m+5 is out (+0x2fc7 bit 8). Each of
 * its units loses its health (+0xd6); with m+4 0 it takes order 0x4c and action 0x1a
 * (+0x10e bit 20), else it is killed (`net_kill_unit`, animation 0x20). Every virus
 * (types 0x7c-0x7f) of a player infected by it (+0x2dda set, +0x2df3 the player) is
 * removed, announced to the local player's. 0 */
uint32_t __cdecl net_in_defeat(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    uint32_t p = P(uint32_t, m, 5);
    I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7) |= 0x100;
    for (int32_t i = 0; i < I(int32_t, 0x1b43);) {
        uint16_t id = (uint16_t)I(uint32_t *, 0xd67a)[i++];
        uint8_t *u;
        if (!id || !(u = I(uint8_t **, ISO_UNITS)[id]) || P(uint8_t, u, 0x14) != p)
            continue;
        P(uint16_t, u, 0xd6) = 0;
        if (!m[4]) {
            unit_order(id, 0x4c, 1, 0);
            unit_set_action(id, 0x1a, 1, 0);
            P(uint32_t, u, 0x10e) |= 0x100000;
        } else {
            net_kill_unit(id, 0x20, 0, 0);
        }
    }
    for (uint32_t q = 0; (int32_t)q < I(int32_t, 0x1b1f); q++) {
        if (!I(uint8_t, q * ISO_PLAYER_SIZE + 0x2dda) || I(uint8_t, q * ISO_PLAYER_SIZE + 0x2df3) != p)
            continue;
        for (int32_t i = 0; i < I(int32_t, 0x1b43);) {
            uint16_t id = (uint16_t)I(uint32_t *, 0xd67a)[i++];
            uint8_t *u;
            if (id && (u = I(uint8_t **, ISO_UNITS)[id]) && P(uint8_t, u, 0x14) == q && P(int32_t, u, 0xc) > 0x7b &&
                P(int32_t, u, 0xc) < 0x80)
                virus_remove(id, I(uint32_t, 0x1b65) == q);
        }
    }
    return 0;
}

/* 0x10036f47 (0xc20): a remote mobile unit's next path point. The unit (existing, not
 * dying, below type 0x40 or above 0x9f) takes the goal m+0xb/m+0xd; a new path point of
 * its player (`vector_new`) gets the place m+6/m+8, facing m+10 and m+0x12, marked sent
 * (+10 bit 8), and either starts the unit's path (+0x113, `unit_path_follow`) or goes on
 * its end (`path_extend`). The point then leads to m+0xf, or to -2 for a positive one.
 * 0 for a unit refused or no point left */
uint32_t __cdecl net_in_path_point(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)from;
    g_iso = iso;
    uint8_t *u = unit_of(m);
    if (!alive(u))
        return 0;
    if (P(int32_t, u, 0xc) >= 0x40 && P(int32_t, u, 0xc) <= 0x9f)
        return 0;
    P(uint16_t, u, 0x70) = P(uint16_t, m, 0xb);
    P(uint16_t, u, 0x72) = P(uint16_t, m, 0xd);
    int32_t last = path_last(HI_ID(m, 4));
    int32_t v = vector_new(P(uint8_t, u, 0x14), (uint8_t)P(uint32_t, u, 0xc));
    if (v < 1)
        return 0;
    uint8_t *e = I(uint8_t *, 0x1984) + v * 0x12;
    P(uint16_t, e, 4) = P(uint16_t, m, 6);
    P(uint16_t, e, 6) = P(uint16_t, m, 8);
    P(uint8_t, e, 9) = m[10];
    P(uint16_t, e, 0x10) = P(uint16_t, m, 0x12);
    P(uint16_t, e, 10) |= 0x100;
    if (last < 1) {
        P(int16_t, u, 0x113) = (int16_t)v;
        unit_path_follow(HI_ID(m, 4), v, 1);
    } else {
        path_extend(HI_ID(m, 4), v);
    }
    vector_link(v, P(int16_t, m, 0xf) > 0 ? -2 : P(int16_t, m, 0xf), 1);
    return 1;
}

/* 0x10041cca (0xc62, under the network lock): player `from` (id plus 1, not gone) waits for
 * the others (m+4 set): unless the game already waits (+0x180), it holds the pause
 * (+0xd916, +0xd918 0); its wait count +0x2fc4 goes up, its timeout is 0x2d, it is waiting
 * (flag bit 2) and the game waits. With m+4 0 it waits no more, and the first player still
 * in the match (bit 9) who waits or is flagged 1, and is not gone, holds the pause with its
 * timeout (+0x1b09, +0x1b05). 0 for a player gone, else 1 */
uint32_t __cdecl net_in_waiting(uint8_t *iso, int32_t from, const uint8_t *m)
{
    (void)iso;
    int32_t p = from - 1;
    if (I(int32_t, 0xd813))
        EnterCriticalSection(CS_NET);
    if (NETF(p) >> 3 & 1) {
        if (I(int32_t, 0xd813))
            LeaveCriticalSection(CS_NET);
        return 0;
    }
    if (!P(int32_t, m, 4)) {
        NETF(p) &= 0xfffb;
        for (int32_t q = 0; q < I(int32_t, 0x1b1f); q++) {
            uint16_t f = NETF(q);
            if ((f >> 9 & 1) && ((f & 1) || (f >> 2 & 1)) && !(f >> 3 & 1)) {
                I(uint8_t, 0xd916) = (uint8_t)q;
                I(int32_t, 0x1b09) = I(int16_t, q * ISO_PLAYER_SIZE + 0x2fc5);
                I(int32_t, 0x1b05) = q;
                break;
            }
        }
    } else {
        if (!I(uint8_t, 0x180)) {
            I(uint8_t, 0xd916) = (uint8_t)p;
            I(int32_t, 0xd918) = 0;
        }
        I(uint8_t, p * ISO_PLAYER_SIZE + 0x2fc4)++;
        I(int16_t, p * ISO_PLAYER_SIZE + 0x2fc5) = 0x2d;
        NETF(p) |= 4;
        I(uint8_t, 0x180) = 1;
    }
    if (I(int32_t, 0xd813))
        LeaveCriticalSection(CS_NET);
    return 1;
}

#define NAME(p) ((const char *)(g_iso + (p) * ISO_PLAYER_SIZE + 0x1b6d))

/* a chat line to every player still in the match (to all outside a network game) */
static void tell_all(const char *text)
{
    for (int32_t q = 0; q < I(int32_t, 0x1b1f); q++)
        if (!I(int32_t, 0x175) || (NETF(q) >> 9 & 1))
            net_chat_send((uint32_t)q, text, 0);
}

/* 0x10056feb (exported): the alliance key, in a network game with alliances allowed
 * (+0x118) and the local player not out. Without `reply` the other player is the owner of
 * the one unit selected ("** Must select one unit for alliances **" otherwise); with it,
 * the player whose offer is showing (+0x1c, until +0x20). An ally becomes an enemy again
 * (0xc82, its colour by relation, "breaking alliance", 0x3f); otherwise without `reply`
 * an offer goes out (0xc80, "requesting alliance", and to that player "Press 'Y' to
 * accept ..."); with `reply` and its offer pending, the alliance forms (0xc84, 0x10091400,
 * the ally colour, units stop attacking each other, "formed alliance", 0x3e). */
void __cdecl IsoToggleAlliedC(uint8_t *iso, int32_t reply)
{
    g_iso = iso;
    if (!I(int32_t, 0x175))
        return;
    uint32_t me = I(uint32_t, 0x1b65), other = me;
    if (!I(int32_t, 0x118) || (NETF(me) >> 8 & 1))
        return;
    char text[0x80];
    if (!reply) {
        int32_t n = 0;
        for (uint32_t q = 0; (int32_t)q < 8; q++)
            if (I(int32_t, 0x1b23 + q * 4) > 0 && me != q) {
                other = q;
                n += I(int32_t, 0x1b23 + q * 4);
            }
        if (me == other || n != 1) {
            status_text((const char *)ORIG_PTR(0x1013e968), 2000);
            return;
        }
        uint16_t id = *I(uint16_t *, 0x193c + other * 4);
        if (!id || !I(uint8_t **, ISO_UNITS)[id]) {
            status_text((const char *)ORIG_PTR(0x1013e994), 2000);
            return;
        }
    } else {
        if (I(int32_t, 0x1c) == -1 || I(uint32_t, 0x20) < I(uint32_t, 0x17dd)) {
            I(int32_t, 0x1c) = -1;
            I(int32_t, 0x20) = 0;
            return;
        }
        other = I(uint32_t, 0x1c);
    }
    uint8_t bit = (uint8_t)(1u << (other & 0x1f));
    if (!reply && (bit & ALLIES(me))) {
        ALLIES(me) &= (uint8_t)~bit;
        ALLIES(other) &= (uint8_t)~(1u << (I(uint8_t, 0x1b65) & 0x1f));
        OFFERS(me) &= (uint8_t)~bit;
        net_send_ally_break((uint8_t)me, (uint8_t)other);
        if (I(uint8_t, 0xe098) == 1)
            change_colour(iso, other, -2);
        radar_redraw_wells();
        wsprintfA(text, (const char *)ORIG_PTR(0x1013e9c0), NAME(me), NAME(other));
        tell_all(text);
        player_announce(I(uint32_t, 0x1b65), 0x3f, 1);
    } else if (!reply || !(bit & OFFERS(me))) {
        if (reply)
            return;
        net_send_ally_offer((uint8_t)me, (uint8_t)other);
        wsprintfA(text, (const char *)ORIG_PTR(0x1013e9fc), NAME(me), NAME(other));
        for (int32_t q = 0; q < I(int32_t, 0x1b1f); q++) {
            if (I(int32_t, 0x175) && !(NETF(q) >> 9 & 1))
                continue;
            if ((uint32_t)q == other) {
                wsprintfA(text, (const char *)ORIG_PTR(0x1013ea1c), NAME(me));
                net_chat_send((uint32_t)q, text, 0);
                wsprintfA(text, (const char *)ORIG_PTR(0x1013ea4c), NAME(me), NAME(other));
            } else {
                net_chat_send((uint32_t)q, text, 0);
            }
        }
    } else {
        OFFERS(me) &= (uint8_t)~bit;
        ALLIES(me) |= bit;
        ALLIES(other) |= (uint8_t)(1u << (I(uint8_t, 0x1b65) & 0x1f));
        net_send_ally_accept((uint8_t)me, (uint8_t)other);
        fn_10091400(other);
        if (I(uint8_t, 0xe098) == 1)
            change_colour(iso, other, 1);
        radar_redraw_wells();
        I(int32_t, 0x1c) = -1;
        I(int32_t, 0x20) = 0;
        allies_stop_attacking((uint8_t)me, (uint8_t)other);
        wsprintfA(text, (const char *)ORIG_PTR(0x1013e9e0), NAME(me), NAME(other));
        tell_all(text);
        player_announce(I(uint32_t, 0x1b65), 0x3e, 1);
    }
}
