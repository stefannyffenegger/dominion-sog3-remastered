/* The game logic, 0x10018711-0x10018edb and 0x10019b52-0x1001a434: a left click (or
 * drag) on the map: selecting, ordering the selection to a unit or a place, the box
 * selection. */
#include "iso_core.h"
#include "walls.h"
#include "selhandlers.h"
#include "netbatch.h"
#include "unitselectable.h"
#include "groups.h"
#include "status.h"
#include "healthbar.h"
#include "sound.h"
#include "power.h"
#include "view.h"
#include "display.h"
#include "mouse.h"
#include "popup.h"
#include "orders.h"
#include "click.h"
#include "selmode.h"
#include "weapons.h"
#include "groupmove.h"
#include "structcmd.h"
#include "lineofsight.h"
#include "crt.h"
#include "strfmt.h"
#include "platform.h"
#include "buttons.h"
#include "editor.h"

/* not rewritten yet (names ours, provisional) */
#define unit_can_reach ((int(__cdecl *)(uint32_t, uint32_t, int, int))(void *)&unit_can_attack)
#define unit_repair ((void(__cdecl *)(uint32_t, int))(void *)&struct_repair)
#define link_possible ((int(__cdecl *)(uint32_t, uint32_t))(void *)&unit_fire_line_clear)
#define g_rand crt_rand

typedef void(__cdecl *SpecialHandler)(uint32_t id);
#define unit_special_handler(type) GP(SpecialHandler, 0x101545f4 + (type) * 0x44)

#define SEL_CAN I(uint16_t, 0xe099)
#define LOCAL I(int32_t, ISO_LOCAL_PLAYER)
#define MOD_ADD I(int32_t, 0xd7af)    /* the add-to-selection modifier is down */
#define MOD_ORDER I(int32_t, 0xd79b)  /* the order modifier is down */
#define MOD_FORCE I(int32_t, 0xd797)  /* the force (attack anything) modifier is down */
#define CLICK_X I(int32_t, 0xbf2c)    /* the press (and the drag box 0xbf2c-0xbf38) */
#define CLICK_Y I(int32_t, 0xbf30)

/* adds unit `id` to the selection list of `player` */
static void select_into(int32_t player, uint16_t id, uint8_t *u)
{
    selected((uint32_t)player)[SELECTED_N(player)] = id;
    SELECTED_N(player)++;
    P(uint8_t, u, U_SELECTED) = 1;
    if (P(uint8_t, u, U_SEL_STATE) == 1)
        P(uint8_t, u, U_SEL_STATE) = 2;
}

/* 0x10019b52: adds the local player's unit `id` to the selection; it says its "selected"
 * line unless *voice already holds one */
int __cdecl selection_add(uint32_t id, int *voice)
{
    uint8_t *u = iso_unit((int)(id & 0xffff));
    if (!unit_selectable((uint16_t)id))
        return 0;
    select_into(LOCAL, (uint16_t)id, u);
    unit_health_bar(id, 0);
    if (!*voice)
        *voice = unit_voice(u, 1, 0, 1);
    return 1;
}

/* 0x10019c41: selects another player's unit `id` alone, in its owner's list */
int __cdecl selection_foreign(uint32_t id)
{
    uint8_t *u = iso_unit((int)(id & 0xffff));
    uint32_t owner = P(uint8_t, u, U_PLAYER);
    if (!unit_selectable((uint16_t)id))
        return 0;
    selection_clear((int)owner);
    select_into((int32_t)owner, (uint16_t)id, u);
    unit_health_bar(id, 0);
    return 1;
}

/* 0x1001a3a0: the marker where a move order goes */
int __cdecl move_marker(int x, int y)
{
    uint32_t slot = effect_slot_take(0, 0);
    if ((int32_t)slot < 0 || (int32_t)slot >= (int32_t)I(uint16_t, 0xd6e7))
        return 0;
    effect_start(PP(void *, IP(uint8_t *, 0xd6e9) + 6 + slot * 0xe, 0), 19000, x, y, 0x684, 8, 0, 0, 0, 0x20, 0);
    return 1;
}

/* 0x10019d0a: a click on the ground with units selected: they move there */
int __cdecl click_move(void)
{
    if (I(uint8_t, 0xeea) & 2) {
        /* debug: paint the clicked tile with a random ground tile */
        int x = CLICK_X, y = CLICK_Y, cx, cy;
        int32_t cell = IsoVTilePos(g_iso, &x, &y, &cx, &cy);
        P(uint8_t, PP(uint8_t *, IP(uint8_t *, 0x1960), 0x10), cell) = (uint8_t)(g_rand() % 5 + 0x37);
        IsoRefreshScreen(g_iso);
    }
    if (!(SEL_CAN & 0x80))
        return 0;
    if (!SELECTED_N(LOCAL))
        return 0;
    int x = CLICK_X, y = CLICK_Y;
    group_move(LOCAL, x, (uint32_t)y, MOD_ADD ? 0 : 2, 10, 0, MOD_FORCE == 0);
    move_marker(x, y);
    for (int i = 0; i < SELECTED_N(LOCAL); i++) {
        uint16_t v = selected((uint32_t)LOCAL)[i];
        if (v && iso_unit(v) && !(P(uint32_t, iso_unit(v), U_FLAGS) & (1u << 0x19)) && unit_group_slot(v) > 0)
            group_follow(v);
    }
    return 1;
}

/* 0x10019f47: the drag box: selects the local player's units in it (added with the
 * add modifier) */
int __cdecl box_select(void)
{
    RECT r;
    if (!MOD_ADD)
        selection_clear(LOCAL);
    for (int i = 0; i < I(int32_t, ISO_UNIT_COUNT); i++) {
        uint32_t v = IP(uint32_t *, ISO_UNIT_LIST)[i];
        uint16_t id = (uint16_t)v;
        uint8_t *u = iso_unit(id);
        if (!unit_selectable(id) || !id || !u || !(P(uint32_t, u, U_FLAGS) & 0x40) || (P(uint32_t, u, 0x10e) & 0x8000))
            continue;
        if (P(uint8_t, u, U_SEL_STATE) == 1)
            P(uint8_t, u, U_SEL_STATE) = 2;
        SpriteGetBounds(IP(void *, ISO_HSL), PP(void *, u, 4), (RECT *)(u + 0xc6));
        if (rc_intersect(&r, (RECT *)(g_iso + 0xbf2c), (RECT *)(u + 0xc6)) && P(uint8_t, u, U_PLAYER) == (uint32_t)LOCAL &&
            P(int32_t, u, U_ID_TYPE) < 0x50 && P(int32_t, u, U_CLASS) != 0x40 &&
            (P(uint8_t, u, 0x147) != 'E' || P(int32_t, PP(uint8_t *, u, 0x32), 0x74) == 1)) {
            select_into(LOCAL, id, u);
            unit_health_bar(id, 0);
        }
    }
    return 1;
}

/* 0x1001a166: the last selected structure and the clicked one (both of types 0x40-0x4f,
 * same owner): links them, or removes their link */
int __cdecl structure_link(uint32_t id)
{
    uint8_t *u = iso_unit((int)(id & 0xffff));
    uint16_t last = selected((uint32_t)LOCAL)[SELECTED_N(LOCAL) - 1];
    uint8_t *l = iso_unit(last);
    if (!last || !l)
        return 0;
    int32_t lt = P(int32_t, l, U_ID_TYPE), ut = P(int32_t, u, U_ID_TYPE);
    if (lt < 0x40 || lt > 0x4f || ut < 0x40 || ut > 0x4f || P(uint8_t, l, U_PLAYER) != P(uint8_t, u, U_PLAYER) ||
        (id & 0xffff) == last)
        return 0;
    if (unit_direction(last, id) == -1 || (P(uint32_t, l, U_FLAGS) & 0x1000) || (P(uint32_t, u, U_FLAGS) & 0x1000) ||
        !P(int16_t, l, 0x42) || !P(int16_t, u, 0x42))
        return 0;
    if (wall_linked(last, id)) {
        if (I(int, 0x175))
            net_send_wall(last, id, 0);
        wall_unlink(last, id);
        return 1;
    }
    if (link_possible(last, id)) {
        walls_connect(last, id, 0, 1);
        if (I(int, 0x175))
            net_send_wall(last, id, 1);
        return 1;
    }
    return 0;
}

/* (ours) how map_click is used: the original's left click, or with the modern mouse
 * buttons the right click's orders (no selecting) */
enum { CLICK_CLASSIC, CLICK_ORDER };
static int g_click_mode = CLICK_CLASSIC;

/* 0x10018711: a left click (or a drag) on the map has ended */
int __cdecl map_click(void)
{
    int voice = 0, stagger = 0, done = 0;
    uint8_t kind;
    uint16_t id;
    if (I(int32_t, 0xdaf0))
        return 0;
    int click = mouse_click_kind(&kind, &id);
    if (!click || !id) {
        if (!click)
            return box_select();
        if (!MOD_ORDER)
            return click_move();
        if ((SEL_CAN & 0x400) && cell_free_for_cursor(I(int32_t, 0xd76d), I(uint32_t, 0xd771), 1)) {
            IsoActivateSelectionMode(g_iso, 0x3f2, 1, 0);
            mode_patrol_click(I(uint32_t, 0xc30f), CLICK_X - I(int32_t, 0xcd82), CLICK_Y - I(int32_t, 0xcd86), 1, 0, 0);
            return 1;
        }
        return 0;
    }
    uint8_t *u = iso_unit(id);
    if (!u)
        return 0;
    uint32_t owner = P(uint8_t, u, U_PLAYER);
    int own = owner == (uint32_t)LOCAL;
    int friendly = (own || ((1 << (I(uint8_t, ISO_LOCAL_PLAYER) & 0x1f)) & I(uint8_t, 0x1ba0 + owner * ISO_PLAYER_SIZE))) &&
                   !MOD_FORCE;
    if (own) {
        switch (I(int32_t, 0xd77d)) { /* the cursor's operation */
        case 6:
            return struct_sell(id);
        case 8:
            if (MOD_FORCE || (unit_repairing(id) && power_unit_counts(u)))
                unit_repair(id, 0);
            return 0;
        case 10:
            return struct_upgrade(id);
        }
    }
    int32_t n = SELECTED_N(LOCAL);
    if (P(int32_t, u, U_CLASS) >= 0x88 && P(int32_t, u, U_CLASS) <= 0x9f && !MOD_FORCE && (SEL_CAN & 0x80))
        return click_move();
    if (own && MOD_ADD && !MOD_ORDER && g_click_mode != CLICK_ORDER) {
        if (P(uint8_t, u, U_SELECTED)) {
            selection_remove(id, (uint32_t)LOCAL, 1);
            return 1;
        }
        return selection_add(id, &voice);
    }
    if (n) {
        if (n == 1) {
            uint16_t first = selected((uint32_t)LOCAL)[0];
            if (own && P(uint8_t, u, U_SELECTED)) {
                SpecialHandler h = unit_special_handler(P(int32_t, u, U_ID_TYPE));
                if (h)
                    h(id);
                return 1;
            }
            if (unit_can_reach(first, id, 1, 0))
                done = order_type21(first, id, &voice);
            else
                done = structure_link(id);
        }
        if (MOD_ORDER && !MOD_ADD) {
            if (friendly) {
                order_guard(id, 1, 0, 0, 0);
                status_text(ORIG_PTR(0x10130690), 2000);
            } else if (SEL_CAN & 0x200) {
                order_detonate_at(id);
                status_text(ORIG_PTR(0x101306b4), 2000);
            }
            done = 1;
        }
        if (!done)
            for (int i = 0; i < n; i++) {
                uint16_t v = selected((uint32_t)LOCAL)[i];
                if (!v || !iso_unit(v))
                    continue;
                int32_t vt = P(int32_t, iso_unit(v), U_ID_TYPE);
                int engineer = vt >= 0x10 && vt <= 0x13;
                if (own && friendly && !engineer) {
                    if (P(int32_t, u, U_CLASS) == 100)
                        done |= order_enter(v, id, &voice);
                    else if (P(int32_t, PP(uint8_t *, u, 0x32), 0xe0))
                        done |= order_board(v, id, &voice);
                }
                if (friendly) {
                    if (engineer)
                        done |= order_engineer(v, id, &voice, &stagger);
                } else {
                    done |= order_attack(v, id, &voice, &stagger);
                }
            }
    }
    if (!done && g_click_mode == CLICK_ORDER)
        return n ? click_move() : 0; /* (ours: no order for that unit: go there) */
    if (own && !done) {
        for (int p = 0; p < I(int32_t, 0x1b1f); p++)
            if (LOCAL != p || !MOD_FORCE)
                selection_clear(p);
        selection_add(id, &voice);
    } else if (!own && !done) {
        for (int p = 0; p < I(int32_t, 0x1b1f); p++)
            selection_clear(p);
        done = selection_foreign(id);
    }
    return done;
}

/* ---- (ours) the modern mouse buttons and the double click ---- */

#define MOUSE_UNIT I(uint16_t, 0xd781) /* the unit under the mouse */
#define MOUSE_OP I(int32_t, 0xd77d)    /* the cursor's operation (6 sell, 8 repair, 10 upgrade) */
#define SEL_MODE I(uint32_t, 0xc303)   /* a selection mode's handler for the next click */
#define MAP_RECT 0xd787                /* the map's part of the screen */
#define DOUBLE_CLICK_MS 500

/* [Remastered] MouseButtons: modern (the default) the left button selects, the right one
 * gives orders; classic the original's */
int mouse_buttons_modern(void)
{
    static int known = -1;
    if (known < 0) {
        char v[16];
        plat_ini_string("Remastered", "MouseButtons", "modern", v, sizeof v, "Dominion.ini");
        known = (v[0] | 0x20) != 'c'; /* anything but classic */
    }
    return known;
}

/* a unit the drag box could select (box_select's test) */
static int box_selectable(uint16_t id, uint8_t *u)
{
    return id && u && unit_selectable(id) && (P(uint32_t, u, U_FLAGS) & 0x40) && !(P(uint32_t, u, 0x10e) & 0x8000) &&
           P(uint8_t, u, U_PLAYER) == (uint32_t)LOCAL && P(int32_t, u, U_ID_TYPE) < 0x50 &&
           P(int32_t, u, U_CLASS) != 0x40 && (P(uint8_t, u, 0x147) != 'E' || P(int32_t, PP(uint8_t *, u, 0x32), 0x74) == 1);
}

/* a double click on one of the local player's units: all of its kind on the screen (added
 * to the selection with the add modifier) */
static int select_kind_on_screen(uint16_t clicked)
{
    uint8_t *cu = iso_unit(clicked);
    if (!box_selectable(clicked, cu))
        return 0;
    /* the original's double click (a click on the unit selected alone) has its own action
     * for some kinds: the Recon scouts, the transport pads land, some fire. Those keep it;
     * the others only showed their weapon's range */
    void *special = (void *)unit_special_handler(P(int32_t, cu, U_ID_TYPE));
    if (special && special != (void *)unit_show_range)
        return 0;
    int32_t type = P(int32_t, cu, U_ID_TYPE), voice = 0;
    RECT view = *(RECT *)(g_iso + MAP_RECT), r;
    view.left += I(int32_t, 0xcd82), view.right += I(int32_t, 0xcd82);
    view.top += I(int32_t, 0xcd86), view.bottom += I(int32_t, 0xcd86);
    if (!MOD_ADD)
        for (int p = 0; p < I(int32_t, 0x1b1f); p++)
            selection_clear(p);
    for (int i = 0; i < I(int32_t, ISO_UNIT_COUNT); i++) {
        uint16_t id = (uint16_t)IP(uint32_t *, ISO_UNIT_LIST)[i];
        uint8_t *u = iso_unit(id);
        if (!box_selectable(id, u) || P(int32_t, u, U_ID_TYPE) != type || P(uint8_t, u, U_SELECTED))
            continue;
        SpriteGetBounds(IP(void *, ISO_HSL), PP(void *, u, 4), (RECT *)(u + 0xc6));
        if (!rc_intersect(&r, &view, (RECT *)(u + 0xc6)))
            continue;
        select_into(LOCAL, id, u);
        unit_health_bar(id, 0);
        if (!voice)
            voice = unit_voice(u, 1, 0, 1);
    }
    return 1;
}

/* the modern left click: selects, never orders (the cursor's tools, a selection mode and
 * the order modifier keep the original click) */
static int click_select(void)
{
    uint8_t kind;
    uint16_t id;
    int voice = 0;
    if (MOUSE_OP == 6 || MOUSE_OP == 8 || MOUSE_OP == 10 || SEL_MODE || MOD_ORDER)
        return map_click();
    if (!mouse_click_kind(&kind, &id))
        return box_select();
    uint8_t *u = id ? iso_unit(id) : NULL;
    if (!u) {
        for (int p = 0; p < I(int32_t, 0x1b1f); p++)
            selection_clear(p);
        return 1;
    }
    if (P(uint8_t, u, U_PLAYER) != (uint32_t)LOCAL) {
        for (int p = 0; p < I(int32_t, 0x1b1f); p++)
            selection_clear(p);
        return selection_foreign(id);
    }
    if (MOD_ADD) {
        if (P(uint8_t, u, U_SELECTED)) {
            selection_remove(id, (uint32_t)LOCAL, 1);
            return 1;
        }
        return selection_add(id, &voice);
    }
    for (int p = 0; p < I(int32_t, 0x1b1f); p++)
        selection_clear(p);
    return selection_add(id, &voice);
}

/* the left button came up after a click or drag (drag_end): a double click on one of the
 * local player's units selects its kind on the screen; otherwise the scheme's click */
int __cdecl map_left_click(void)
{
    static uint32_t last_at;
    static uint16_t last_id;
    if (I(int32_t, 0xdaf0))
        return 0;
    if (editor_click())
        return 1;
    int32_t dx = CLICK_X - I(int32_t, 0xbf34), dy = CLICK_Y - I(int32_t, 0xbf38);
    int click = dx >= -10 && dx <= 10 && dy >= -10 && dy <= 10; /* (mouse_click_kind's test) */
    uint16_t id = click ? MOUSE_UNIT : 0;
    uint32_t now = iso_time_ms();
    if (id && id == last_id && now - last_at <= DOUBLE_CLICK_MS && !MOD_ORDER && !MOD_FORCE && !SEL_MODE &&
        MOUSE_OP != 6 && MOUSE_OP != 8 && MOUSE_OP != 10) {
        last_id = 0;
        if (select_kind_on_screen(id))
            return 1;
    }
    last_id = id, last_at = now;
    return mouse_buttons_modern() ? click_select() : map_click();
}

/* the modern right click on the map with units selected: the original left click's
 * orders at the mouse. 0 if it is not one (nothing selected) */
int __cdecl map_right_click(void)
{
    if (I(int32_t, 0xdaf0) || !SELECTED_N(LOCAL) || SEL_MODE)
        return 0;
    I(int32_t, 0xbf2c) = I(int32_t, 0xbf34) = I(int32_t, 0xd76d);
    I(int32_t, 0xbf30) = I(int32_t, 0xbf38) = I(int32_t, 0xd771);
    g_click_mode = CLICK_ORDER;
    map_click();
    g_click_mode = CLICK_CLASSIC;
    return 1;
}
