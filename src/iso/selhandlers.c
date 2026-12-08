/* The game logic, 0x10073f47-0x100764b2: the selection modes' click handlers (installed by
 * IsoActivateSelectionMode, selmode.c: called with message 2000 when installed, 3000 when
 * replaced, 4000/5000 to hide or show their markers, otherwise for a click at (x, y) on the
 * screen) and the orders they give the local player's selection (+0x193c, count +0x1b23).
 * Not reached by a test. */
#include "iso_core.h"
#include "smallexp.h"
#include "cursor.h"
#include "selmode.h"
#include "status.h"
#include "tilepos.h"
#include "sound.h"
#include "unitheal.h"
#include "unitstand.h"
#include "unittarget.h"
#include "orders2.h"
#include "click.h"
#include "unitorder.h"
#include "unitsettarget.h"
#include "spot.h"
#include "unitmove.h"
#include "aievent.h"
#include "combat.h"
#include "vecscore.h"
#include "selhandlers.h"
#include "strfmt.h"

#define UNIT(id) IPA(uint8_t *, ISO_UNITS, (id) & 0xffff)
#define ME I(int32_t, 0x1b65)
#define SEL_N I(int32_t, 0x1b23 + ME * 4)
#define SEL(i) IP(uint16_t *, 0x193c + ME * 4)[i]
#define POINTS ((int32_t *)ORIG_PTR(0x1017c588)) /* six x, y pairs */
#define MARKER_RES ((uint32_t *)ORIG_PTR(0x1017c5d0))
#define MARKER(i) PTR32_AT(void *, ORIG_PTR(0x1017c5b8), i)
#define MARKER_SET(i, v) PTR32_AT_SET(void *, ORIG_PTR(0x1017c5b8), i, v)
#define DELAYS ((int32_t *)ORIG_PTR(0x1017c5e8))

/* a clicked unit that is inside something (state 0x10) or carried (+0x3e bit 25) */
static int unit_hidden(uint32_t id)
{
    uint8_t *u = UNIT(id);
    return u && (P(uint8_t, u, 0x196) == 0x10 || (P(uint32_t, u, 0x3e) >> 25 & 1));
}

/* 0x10073f47: the ally mode's handler: only cancelling */
void __cdecl mode_ally_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg)
{
    (void)id, (void)x, (void)y, (void)a, (void)b;
    DebugStr((const char *)ORIG_PTR(0x10146b20));
    if (msg == 3000) {
        DebugStr((const char *)ORIG_PTR(0x10146b38));
        IsoSetMouseCursorOp(g_iso, 1);
    }
}

/* 0x10075606: the recon mode's handler: only cancelling */
void __cdecl mode_recon_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg)
{
    (void)id, (void)x, (void)y, (void)a, (void)b;
    DebugStr((const char *)ORIG_PTR(0x101471f4));
    if (msg == 3000) {
        DebugStr((const char *)ORIG_PTR(0x1014720c));
        IsoSetMouseCursorOp(g_iso, 1);
    }
}

/* 0x100751dd: an empty handler */
void __cdecl mode_none_click(void) {}

/* 0x10073f90: the patrol mode: up to six points (+0xc307 so far) with markers (copies of
 * resource +0x1b5d). Clicking the first point again with one point set guards that spot;
 * the first or last point again ends: a circuit (3000) or a path (2000) for the selection
 * ("Patrol circuit set (%d points)", "Patrol path set (%d points)"). Fogged or blocked
 * cells (+0xd779 15) are refused. With `a`, the cursor changes. */
void __cdecl mode_patrol_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg)
{
    (void)b;
    int first = 0, again = 0;
    DebugStr((const char *)ORIG_PTR(0x10146b4c));
    if (UNIT(id) && unit_hidden(id))
        return;
    if (msg == 4000 || msg == 5000) {
        for (int32_t i = 0; i <= I(int32_t, 0xc307); i++)
            if (MARKER(i))
                SpriteShow(IP(void *, ISO_HSL), MARKER(i), I(uint32_t, 0xc307), msg == 5000);
    } else if (msg == 3000) {
        DebugStr((const char *)ORIG_PTR(0x10146b64));
        IsoSetMouseCursorOp(g_iso, 1);
        status_text(0, 0);
        for (int i = 0; i < 6; i++) {
            if (MARKER(i))
                RtDelete(IP(void *, ISO_APP), MARKER_RES[i]);
            MARKER_RES[i] = 0;
            MARKER_SET(i, 0);
        }
    } else if (msg == 2000) {
        if (SEL_N < 1) {
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
            return;
        }
        status_text((const char *)ORIG_PTR(0x10146b78), 0);
        if (!a)
            IsoSetMouseCursorOp(g_iso, 0xf);
        uint16_t lead = SEL(0);
        I(int32_t, 0xc307) = 0;
        I(uint32_t, 0xc30f) = lead;
        SpriteSetMergeDefault(IP(void *, ISO_HSL), 1);
        for (int i = 0; i < 6; i++) {
            POINTS[i * 2] = 0;
            POINTS[i * 2 + 1] = 0;
            DELAYS[i] = 0;
            MARKER_RES[i] = RtCopy(IP(void *, ISO_APP), I(uint32_t, 0x1b5d));
            RtLoad(IP(void *, ISO_APP), MARKER_RES[i]);
            MARKER_SET(i, PTR32_AT(void *, RtGetResource(IP(void *, ISO_APP), MARKER_RES[i]), 1));
            I(uint32_t, 0x1858) = MARKER_RES[i];
        }
        SpriteSetMergeDefault(IP(void *, ISO_HSL), I(int32_t, 0xd79f));
    } else if (I(int32_t, 0xd779) == 0xf) {
        status_text((const char *)ORIG_PTR(0x10146b94), 2000);
    } else {
        if (a)
            IsoSetMouseCursorOp(g_iso, 0xe);
        int sx = I(int32_t, 0xcd82) + x, cx, cy;
        uint32_t sy = (uint32_t)(I(int32_t, 0xcd86) + y);
        IsoSnapTilePosC(g_iso, &sx, &sy, &cx, &cy);
        int32_t n = I(int32_t, 0xc307);
        if (POINTS[0] == cx && POINTS[1] == cy)
            again = first = 1;
        /* the last point (for none set yet, the two words before the table, as the original) */
        if (G(int32_t, 0x1017c580 + n * 8) == cx && G(int32_t, 0x1017c584 + n * 8) == cy)
            again = 1;
        if (first && n == 1) {
            order_guard(0, 0, cx, (uint32_t)cy, 0);
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
            status_text((const char *)ORIG_PTR(0x10146bc8), 2000);
        } else if (again) {
            char text[256];
            selection_patrol(POINTS, DELAYS, n, first ? 3000 : 2000);
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
            str_printf(text, (const char *)ORIG_PTR(first ? 0x10146be4 : 0x10146c04), n);
            status_text(text, 2000);
        } else if (n < 6) {
            POINTS[n * 2] = cx;
            POINTS[n * 2 + 1] = cy;
            DELAYS[n] = 5;
            if (MARKER(n)) {
                SpriteSetPosition(IP(void *, ISO_HSL), MARKER(n), cx, cy, 0);
                SpriteSetLevel(IP(void *, ISO_HSL), MARKER(n), cy + 1);
                SpriteShow(IP(void *, ISO_HSL), MARKER(n), (uint32_t)n, 1);
            }
            I(int32_t, 0xc307) = n + 1;
        } else {
            status_text((const char *)ORIG_PTR(0x10146c20), 0);
        }
    }
}

/* 0x10075b23: every unit of the selection goes to detonate at `target` */
void __cdecl order_detonate_at(uint16_t target)
{
    int32_t n = SEL_N;
    for (int32_t i = 0; i < n; i++) {
        uint16_t id = SEL(i);
        if (UNIT(id))
            unit_attack_detonate(id, target, 1);
    }
}

/* 0x10075bcf: the selection guards: unit `follow` (escorting it: +0x1ab, action 0x1f,
 * +0x193 bit 2 on, bit 3 off, bit 6 `follow`... from argument 2) or the point (x, y) (a
 * move there with `flag`, and the move marker). Not inside or carried units, not `follow`
 * itself, only soldiers, vehicles and aircraft but types 0x30-0x37; each says so (voice 4)
 * and halts first. */
void __cdecl order_guard(uint32_t id, uint16_t follow, int32_t x, uint32_t y, uint16_t flag)
{
    int32_t px = x;
    uint32_t py = y;
    if (id) {
        uint8_t *g = UNIT(id);
        if (!g)
            return;
        px = P(int16_t, g, 0x52);
        py = (uint32_t)(int32_t)P(int16_t, g, 0x54);
    }
    for (int32_t i = 0; i < SEL_N; i++) {
        uint32_t s = SEL(i);
        uint8_t *u = UNIT(s);
        if (u && (P(uint8_t, u, 0x196) == 0x10 || (P(uint32_t, u, 0x3e) >> 25 & 1)))
            continue;
        if (s == id || !u || P(int32_t, u, 0xc) >= 0x40 || (P(int32_t, u, 0xc) >= 0x30 && P(int32_t, u, 0xc) <= 0x37))
            continue;
        unit_voice(u, 4, 0, 1);
        unit_halt(s);
        if (!id) {
            unit_move_to(s, px, py, flag);
        } else {
            P(int16_t, u, 0x1ab) = (int16_t)id;
            P(uint16_t, u, 0x193) &= 0xfff7;
            unit_set_action(s, 0x1f, 1, 0);
            P(uint16_t, u, 0x193) |= 4;
            P(uint16_t, u, 0x193) = (uint16_t)((P(uint16_t, u, 0x193) & 0xffbf) | (follow & 1) << 6);
        }
    }
    if (!id)
        move_marker(px, (int)py);
}

/* 0x10075e0c: the clickable object (+0xd67a, +0x1b43 of them; shown, pickable, not
 * vanished) under the screen point (x, y): its sprite picked there or its box containing
 * the map point. A just-shown one (+0x2d 1) is marked for redrawing (2). 0 for none */
int32_t __cdecl object_at_screen(int32_t x, int32_t y)
{
    for (int32_t i = 0; i < I(int32_t, 0x1b43); i++) {
        int32_t id = IP(int32_t *, 0xd67a)[i];
        uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
        if (!id || !u || !(P(uint32_t, u, 0x3e) >> 6 & 1) || !(P(uint32_t, u, 0x3e) >> 10 & 1) ||
            (P(uint32_t, u, 0x10e) >> 15 & 1))
            continue;
        if (P(uint8_t, u, 0x2d) == 1)
            P(uint8_t, u, 0x2d) = 2;
        SpriteGetBounds(IP(void *, ISO_HSL), PP(void *, u, 4), (RECT *)(u + 0xc6));
        if (SpriteIsPicked(IP(void *, ISO_HSL), PP(void *, u, 4), x, y))
            return id;
        int32_t mx = I(int32_t, 0xcd82) + x, my = I(int32_t, 0xcd86) + y;
        if (P(int32_t, u, 0xc6) <= mx && mx < P(int32_t, u, 0xce) && P(int32_t, u, 0xca) <= my && my < P(int32_t, u, 0xd2))
            return id;
    }
    return 0;
}

/* 0x1007608a: unit `id` (types 8-0xb, 0x18-0x1f, 0x24-0x2f) goes to detonate at `target`:
 * it stops attacking, +0x3e bit 23 on, attacks the target, +0x195 bit 1 off; with `voice`
 * it answers */
void __cdecl unit_attack_detonate(uint32_t id, uint16_t target, int32_t voice)
{
    uint8_t *u = UNIT(id);
    if (!u)
        return;
    int32_t t = P(int32_t, u, 0xc);
    if (!((t > 0x17 && t < 0x20) || (t > 7 && t < 0xc) || (t > 0x23 && t < 0x30)))
        return;
    unit_end_attack(id, 1);
    P(uint32_t, u, 0x3e) |= 0x800000;
    unit_attack_target(id, target, 0, 1);
    if (P(uint8_t, u, 0x195) & 2)
        P(uint8_t, u, 0x195) ^= 2;
    if (voice)
        unit_voice(u, 0, 0, 0);
}

/* 0x100763bd: every unit of the selection (soldiers, vehicles and aircraft but kinds
 * 0x30-0x37) answers (voice 4), halts and patrols the points */
void __cdecl selection_patrol(const int32_t *points, const int32_t *delays, int32_t count, int32_t mode)
{
    for (int32_t i = 0; i < SEL_N; i++) {
        uint32_t s = SEL(i);
        uint8_t *u = UNIT(s);
        if (!s || !u || P(int32_t, u, 0x10) >= 0x40 || (P(int32_t, u, 0x10) >= 0x30 && P(int32_t, u, 0x10) <= 0x37))
            continue;
        unit_voice(u, 4, 0, 1);
        unit_halt(s);
        unit_patrol(s, points, delays, count, mode);
    }
}

/* 0x10074692: the guard mode (`b` 1: hold position). It needs a selection; the cursor
 * becomes 0x18. A click on a fogged or blocked cell (+0xd779 0x19) or an enemy (0x1b) is
 * refused; on a friendly object (0x1a) or free ground (0x18) the selection guards the
 * object (it gets +0x193 bit 1) or the point (holding it with `b` 1) */
void __cdecl mode_guard_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg)
{
    (void)a;
    if (UNIT(id) && unit_hidden(id))
        return;
    DebugStr((const char *)ORIG_PTR(0x10146c44));
    int32_t cell = I(int32_t, 0xd779);
    if (msg == 3000) {
        DebugStr((const char *)ORIG_PTR(0x10146c60));
        IsoSetMouseCursorOp(g_iso, 1);
        status_text(0, 0);
    } else if (msg == 2000) {
        if (SEL_N < 1) {
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
            return;
        }
        status_text((const char *)ORIG_PTR(b == 1 ? 0x10146c74 : 0x10146c90), 0);
        uint16_t lead = SEL(0);
        I(int32_t, 0xc307) = 0;
        I(uint32_t, 0xc30b) = b;
        I(uint32_t, 0xc30f) = lead;
        IsoSetMouseCursorOp(g_iso, 0x18);
    } else if (cell == 0x19) {
        status_text((const char *)ORIG_PTR(b == 1 ? 0x10146cb8 : 0x10146ce8), 2000);
    } else if (cell == 0x1b) {
        status_text((const char *)ORIG_PTR(b == 1 ? 0x10146d18 : 0x10146d48), 2000);
    } else if (cell == 0x1a || cell == 0x18) {
        uint32_t o = (uint32_t)object_at_screen(x, y);
        if (!o) {
            order_guard(0, 0, I(int32_t, 0xcd82) + x, (uint32_t)(I(int32_t, 0xcd86) + y), b == 1);
        } else {
            P(uint16_t, UNIT(o), 0x193) |= 2;
            order_guard(o, 1, 0, 0, 0);
        }
        IsoActivateSelectionMode(g_iso, 0, 0, 0);
        status_text((const char *)ORIG_PTR(b == 1 ? 0x10146d68 : !o ? 0x10146da0 : 0x10146d7c), 2000);
    }
}

/* 0x100749fb: the follow mode: a click on an object makes the selection follow it */
void __cdecl mode_follow_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg)
{
    (void)id, (void)a, (void)b;
    DebugStr((const char *)ORIG_PTR(0x10146dbc));
    if (msg == 3000) {
        DebugStr((const char *)ORIG_PTR(0x10146dd8));
        IsoSetMouseCursorOp(g_iso, 1);
    } else if (msg == 2000) {
        DebugStr((const char *)ORIG_PTR(0x10146dec));
        status_text((const char *)ORIG_PTR(0x10146df8), 0);
        IsoSetMouseCursorOp(g_iso, 0);
    } else {
        DebugStr((const char *)ORIG_PTR(0x10146e1c), x, y);
        uint32_t o = (uint32_t)object_at_screen(x, y);
        if (o) {
            DebugStr((const char *)ORIG_PTR(0x10146e38), o);
            P(uint16_t, UNIT(o), 0x193) |= 2;
            order_guard(o, 1, 0, 0, 0);
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
            status_text((const char *)ORIG_PTR(0x10146e48), 2000);
        }
    }
}

/* 0x10074b32: the virus mode: one engineer (types 0x10-0x13) selected; a click on an enemy
 * structure (types 0x40-0x87, not the engineer's player's or an ally's, unless +0xd797)
 * sends the engineer (+0x3e bit 12, target, action 0x41, +0xc2 cleared, +0x195 bit 1 off,
 * an answer) */
void __cdecl mode_virus_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg)
{
    (void)a, (void)b;
    DebugStr((const char *)ORIG_PTR(0x10146e58));
    if (msg == 3000) {
        DebugStr((const char *)ORIG_PTR(0x10146e74));
        IsoSetMouseCursorOp(g_iso, 1);
        status_text(0, 0);
    } else if (msg == 2000) {
        if (SEL_N < 1) {
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
            status_text((const char *)ORIG_PTR(0x10146e88), 0);
        } else if (SEL_N < 2) {
            uint16_t e = SEL(0);
            if (e && UNIT(e)) {
                uint8_t t = P(uint8_t, UNIT(e), 0xc);
                if (t < 0x10 || t > 0x13) {
                    IsoActivateSelectionMode(g_iso, 0, 0, 0);
                    status_text((const char *)ORIG_PTR(0x10146f10), 0);
                } else {
                    status_text((const char *)ORIG_PTR(0x10146ee8), 0);
                    I(uint32_t, 0xc30f) = e;
                    IsoSetMouseCursorOp(g_iso, 0x1d);
                }
            }
        } else {
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
            status_text((const char *)ORIG_PTR(0x10146eb8), 0);
        }
    } else {
        DebugStr((const char *)ORIG_PTR(0x10146f34), x, y);
        int32_t o = object_at_screen(x, y);
        if (!o) {
            status_text((const char *)ORIG_PTR(0x10146f4c), 0);
            return;
        }
        uint8_t *s = IPA(uint8_t *, ISO_UNITS, o);
        if (!s) {
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
            status_text(0, 0);
            return;
        }
        uint8_t *u = UNIT(id);
        uint8_t t = P(uint8_t, s, 0xc);
        int structure = (t >= 0x40 && t <= 0x4f) || (t >= 0x50 && t <= 0x87);
        if (!structure || (!I(int32_t, 0xd797) && (P(uint8_t, u, 0x14) == P(uint8_t, s, 0x14) ||
                                                  (1 << (P(uint8_t, s, 0x14) & 0x1f) &
                                                   I(uint8_t, P(uint8_t, u, 0x14) * ISO_PLAYER_SIZE + 0x1ba0))))) {
            status_text((const char *)ORIG_PTR(0x10146f78), 0);
        } else {
            P(uint32_t, UNIT(id), 0x3e) |= 0x1000;
            unit_set_target((uint16_t)id, (uint16_t)o);
            unit_set_action(id, 0x41, 1, 0);
            P(uint32_t, UNIT(id), 0xc2) = 0;
            if (P(uint8_t, UNIT(id), 0x195) & 2)
                P(uint8_t, UNIT(id), 0x195) ^= 2;
            unit_voice(UNIT(id), 0, 0, 0);
        }
        IsoActivateSelectionMode(g_iso, 0, 0, 0);
        status_text((const char *)ORIG_PTR(0x10146fa4), 0);
    }
}

/* 0x10074fa6: the detonate mode: with a selection that can detonate (+0xe099 bit 9), a
 * click on an enemy object (not the local player's or an ally's, unless +0xd797) sends the
 * selection to detonate at it */
void __cdecl mode_detonate_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg)
{
    (void)id, (void)a, (void)b;
    DebugStr((const char *)ORIG_PTR(0x10146fbc));
    if (msg == 3000) {
        DebugStr((const char *)ORIG_PTR(0x10146fd8));
        IsoSetMouseCursorOp(g_iso, 1);
        status_text(0, 0);
    } else if (msg == 2000) {
        if (SEL_N < 1) {
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
        } else if (!(I(uint16_t, 0xe099) & 0x200)) {
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
            status_text((const char *)ORIG_PTR(0x10147010), 2000);
        } else {
            status_text((const char *)ORIG_PTR(0x10146fec), 0);
            IsoSetMouseCursorOp(g_iso, 0x15);
        }
    } else {
        DebugStr((const char *)ORIG_PTR(0x10147034), x, y);
        int32_t o = object_at_screen(x, y);
        uint8_t *t;
        if (!o) {
            status_text((const char *)ORIG_PTR(0x10147050), 0);
        } else if ((t = IPA(uint8_t *, ISO_UNITS, o))) {
            uint32_t p = P(uint8_t, t, 0x14);
            if (!I(int32_t, 0xd797) && (p == (uint32_t)ME || (I(uint8_t, ME * ISO_PLAYER_SIZE + 0x1ba0) & 1u << (p & 0x1f))))
                status_text((const char *)ORIG_PTR(0x10147078), 0);
            else
                order_detonate_at((uint16_t)o);
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
            status_text((const char *)ORIG_PTR(0x1014709c), 2000);
        }
    }
}

/* 0x100751ed: the digger mode: one Scorp X-Tech (type 0x22) selected; a click on an
 * unfogged cell it may dig to (+0xd779 0x21; 0x22 is refused) sends it there (0x1007549f;
 * with `a`, to unload) */
void __cdecl mode_digger_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg)
{
    (void)b;
    DebugStr((const char *)ORIG_PTR(0x101470b8));
    if (msg == 3000) {
        DebugStr((const char *)ORIG_PTR(0x101470d0));
        IsoSetMouseCursorOp(g_iso, 1);
        status_text(0, 0);
    } else if (msg == 2000) {
        if (SEL_N < 1) {
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
        } else if (SEL_N < 2) {
            uint16_t d = SEL(0);
            if (!d || !UNIT(d)) {
                IsoActivateSelectionMode(g_iso, 0, 0, 0);
            } else if (P(uint8_t, UNIT(d), 0xc) == 0x22) {
                status_text((const char *)ORIG_PTR(0x10147114), 0);
                I(uint32_t, 0xc30f) = d;
                IsoSetMouseCursorOp(g_iso, 0x22);
            } else {
                IsoActivateSelectionMode(g_iso, 0, 0, 0);
                status_text((const char *)ORIG_PTR(0x1014712c), 2000);
            }
        } else {
            IsoActivateSelectionMode(g_iso, 0, 0, 0);
            status_text((const char *)ORIG_PTR(0x101470e4), 2000);
        }
    } else if (I(int32_t, 0xd779) == 0x22) {
        status_text((const char *)ORIG_PTR(0x10147148), 0);
    } else if (I(int32_t, 0xd779) == 0x21) {
        DebugStr((const char *)ORIG_PTR(0x10147178), x, y);
        digger_dig_to(id & 0xffff, I(int32_t, 0xcd82) + x, I(int32_t, 0xcd86) + y, a);
        IsoActivateSelectionMode(g_iso, 0, 0, 0);
        status_text((const char *)ORIG_PTR(a ? 0x10147194 : 0x101471bc), 2000);
    }
}

/* a free, seen map point for a rendezvous or withdrawal point (`msg` of the click): inside
 * the map (32 by 16 in from its edges), its cell not blocked (flags bits 0, 1, 3, 13 and
 * 16-27 clear) and seen by the local player (+0x1904 top byte) */
static void point_click(int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg, uint32_t name, uint32_t cancel,
                        uint32_t prompt, uint32_t bad, uint32_t set)
{
    DebugStr((const char *)ORIG_PTR(name));
    if (msg == 3000) {
        DebugStr((const char *)ORIG_PTR(name == 0x10147220 ? 0x10147240 : 0x10147304));
        IsoSetMouseCursorOp(g_iso, 1);
        status_text((const char *)ORIG_PTR(cancel), 2000);
    } else if (msg == 2000) {
        status_text((const char *)ORIG_PTR(prompt), 0);
        IsoSetMouseCursorOp(g_iso, 0x1f);
    } else if (I(int32_t, 0xd779) == 0x20) {
        status_text((const char *)ORIG_PTR(bad), 0);
    } else {
        int mx = I(int32_t, 0xcd82) + x, sx = 0, sy = 0;
        int my = I(int32_t, 0xcd86) + y;
        if (mx < 0x20 - I(int32_t, 0xd709) || mx > I(int32_t, 0xd709) - 0x20 || my < 0x10 - I(int32_t, 0xd71e) ||
            my > I(int32_t, 0xd71e) - 0x10)
            return;
        int32_t cell = IsoVTilePos(g_iso, &mx, &my, &sx, &sy);
        uint32_t f = IP(uint32_t *, 0x1934)[cell];
        if ((f & 1) || (f >> 1 & 1) || (f >> 16 & 0xfff) || (f >> 13 & 1) || (f >> 3 & 1))
            return;
        if (!((uint8_t)(IP(uint32_t *, 0x1904)[cell] >> 24) & (uint8_t)(1 << (I(uint8_t, 0x1b65) & 0x1f))))
            return;
        IsoSetCommandPointC(g_iso, a, b, x, y);
        IsoActivateSelectionMode(g_iso, 0, 0, 0);
        status_text((const char *)ORIG_PTR(set), 2000);
    }
}

/* 0x1007564f: the rendezvous point mode (`IsoSetCommandPoint` with `a`, `b`) */
void __cdecl mode_rendezvous_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg)
{
    (void)id;
    point_click(x, y, a, b, msg, 0x10147220, 0x10147254, 0x10147278, 0x10147298, 0x101472d0);
}

/* 0x100758b9: the withdrawal point mode, the same */
void __cdecl mode_withdraw_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg)
{
    (void)id;
    point_click(x, y, a, b, msg, 0x101472e8, 0x10147318, 0x10147340, 0x10147360, 0x10147398);
}

/* 0x1007549f: a Scorp X-Tech digger (type 0x22, not in states 'F', 'G' or ';', not busy:
 * +0x113 and +0x11b below 1) digs to the map point (x, y): +0x3e bit 16 on, the point in
 * +0x183/+0x185, where it started in +0x187/+0x189, +0x3e bit 28 `unload`, action 0x11,
 * sound 0x1f */
void __cdecl digger_dig_to(uint32_t id, int32_t x, int32_t y, uint32_t unload)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    if (!u || P(int32_t, u, 0xc) != 0x22 || P(uint8_t, u, 0x147) == 'F' || P(uint8_t, u, 0x147) == 'G' ||
        P(uint8_t, u, 0x196) == ';' || P(int16_t, u, 0x113) >= 1 || P(int16_t, u, 0x11b) >= 1)
        return;
    DebugStr((const char *)ORIG_PTR(0x101471d0), x, y);
    P(uint32_t, u, 0x3e) |= 0x10000;
    P(int16_t, u, 0x17d) = 0;
    P(int16_t, u, 0x183) = (int16_t)x;
    P(int16_t, u, 0x185) = (int16_t)y;
    P(int16_t, u, 0x187) = P(int16_t, u, 0x52);
    P(int16_t, u, 0x189) = P(int16_t, u, 0x54);
    P(uint32_t, u, 0x3e) = (P(uint32_t, u, 0x3e) & 0xefffffff) | (unload & 1) << 28;
    unit_set_action(id, 0x11, 1, 0);
    general_sound(0x1f, P(int16_t, u, 0x52), P(int16_t, u, 0x54), 0, 1);
}

/* 0x10076dbb: a unit halts and takes action 0x23 */
void __cdecl unit_halt_action23(uint32_t id)
{
    unit_halt(id);
    unit_set_action(id, 0x23, 1, 0);
}

/* 0x10076787: unit `id` drives a convoy route of `n` (below 8) points (x, y ints): for
 * each, +0x74/+0x76 the point, a free spot near it, a move order there (one at a time);
 * then +0x193 bit 7, +0x3e bit 25, action 0x10, and the AI hears event 0xd */
void __cdecl unit_convoy(uint32_t id, const int32_t *points, int32_t n)
{
    if (!(id & 0xffff) || n >= 8 || !points)
        return;
    for (int32_t i = 0; i < n; i++) {
        int32_t x = points[i * 2], cell = 0;
        int32_t y = points[i * 2 + 1];
        uint8_t *u = UNIT(id);
        P(int16_t, u, 0x74) = (int16_t)x;
        P(int16_t, u, 0x76) = (int16_t)y;
        formation_spot(id, 0, 1, 0, &x, &y, &cell, 0, 0);
        unit_move_order(id, (int16_t)x, (int16_t)y, 0, 0, 0, 1, 0, 0, 1);
        formation_spot(0, 2, 0, 0, 0, 0, 0, 0, 0);
        DebugStr((const char *)ORIG_PTR(0x101473ec), n, points[i * 2], points[i * 2 + 1]);
    }
    P(uint16_t, UNIT(id), 0x193) |= 0x80;
    P(uint32_t, UNIT(id), 0x3e) |= 0x2000000;
    unit_set_action(id, 0x10, 1, 0);
    ai_event(P(uint8_t, UNIT(id), 0x14), 0xd, id & 0xffff, 0);
}

/* 0x1007698f (exported): outside network games every player's selected units die (kill
 * 0x20; each counted once in the score, +0x3e bit 30) */
void __stdcall IsoAutoKillUnitsC(uint8_t *iso)
{
    g_iso_SET(iso);
    if (I(int32_t, 0x175))
        return;
    for (int p = 0; p < 8; p++)
        for (int32_t i = 0; i < I(int32_t, 0x1b23 + p * 4); i++) {
            uint32_t id = IP(uint16_t *, 0x193c + p * 4)[i];
            uint8_t *u = UNIT(id);
            if (!id || !u)
                continue;
            unit_kill(id, 0x20, 0, 0);
            u = UNIT(id);
            if (!(P(uint32_t, u, 0x3e) >> 30 & 1)) {
                score_unit_killed(P(uint32_t, u, 0x10), P(uint8_t, u, 0x14), P(uint8_t, u, 0x14));
                P(uint32_t, u, 0x3e) |= 0x40000000;
            }
        }
}
