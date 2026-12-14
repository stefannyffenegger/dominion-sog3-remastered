/* The game logic, 0x1005e5e0-0x100600b8: the game window's message handler (the window is
 * subclassed; what it does not take goes on to the engine's handler) and the drag box drawn
 * with GDI or DirectDraw while the mouse is held down. */
#include <string.h>
#include "iso_core.h"
#include "keys.h"
#include "editor.h"
#include "view.h"
#include "cursor.h"
#include "records.h"
#include "popup.h"
#include "click.h"
#include "buttons.h"
#include "healthbar.h"
#include "wndproc.h"
#include "rubber.h"
#include "aislots.h"
#include "selmode.h"
#include "popupitem.h"
#include "walls.h"
#include "debugtime.h"
#include "unitselectable.h"
#include "platform.h"
#include "strfmt.h"

#define APP IP(void *, ISO_APP)
#define ISO_SCROLL_X 0xcd82
#define ISO_SCROLL_Y 0xcd86
#define ISO_VIEW_H 0xd72a
#define CUR_ENABLED 0xd75d
#define CUR_SPRITE 0xd761

#define KEY_CTRL 0xd797
#define KEY_ALT 0xd79b
#define KEY_SHIFT 0xd7af
#define MOUSE_X 0xd76d          /* the mouse on the screen, mapped */
#define MOUSE_Y 0xd771
#define MOUSE_OP 0xd77d         /* the cursor's operation */
#define MOUSE_UNIT 0xd781       /* short: the unit under the mouse */
#define MAP_RECT 0xd787         /* the map's part of the screen (RECT) */
#define DIRECTDRAW 0xd79f       /* the box is drawn by the engine (DirectDraw); always since step 3b,
                                 * which dropped the windowed mode's GDI box */
#define HANDLE_MOUSE 0xd7a3     /* the map takes mouse input */
#define RIGHT_DOWN 0xd7a7
#define DRAGGING 0xd7ab
#define DRAG_LAST 0xd7c7        /* the last point (x, y) */
#define OLD_PROC 0xd7cf         /* the engine's window handler */
#define DRAG_ORIGIN 0xd7df
#define DRAG_BOX 0xd7e7         /* left, top, right, bottom */
#define DRAG_HANDLER 0xd7f7     /* the script's handler for a finished drag */
#define RIGHT_DOWN_AT 0xd7ff    /* timeGetTime of the last right press */
#define POPUP_DELAY 0xdac8      /* a right click shorter than this does not open the popup */
#define POPUP_ENABLED 0xdacc
#define POPUP_SHOWN 0xdaf0
#define POPUP_RECT 0xdaf8

#define EDITPATH_GetEditMode ((int(__cdecl *)(void))(void *)&EDITPATH_GetEditModeC)
#define IsoHidePopupMenu ((void(__stdcall *)(uint8_t *))(void *)&IsoHidePopupMenuC)

typedef void(__cdecl *click_hook)(uint32_t, int32_t, int32_t, uint32_t, uint32_t, int);

static int key_down(int vk) { return (int16_t)plat_key_now(vk) & 0x8000; }

static uint32_t g_forced; /* (ours) 0x100 | KEYS_*: the modifiers of a key of [Keys] */

static void read_modifiers(void)
{
    if (g_forced) {
        I(uint32_t, KEY_CTRL) = (g_forced & KEYS_CTRL) != 0;
        I(uint32_t, KEY_SHIFT) = (g_forced & KEYS_SHIFT) != 0;
        I(uint32_t, KEY_ALT) = (g_forced & KEYS_ALT) != 0;
        return;
    }
    I(uint32_t, KEY_CTRL) = key_down(PLAT_VK_CONTROL);
    I(uint32_t, KEY_SHIFT) = key_down(PLAT_VK_SHIFT);
    I(uint32_t, KEY_ALT) = key_down(PLAT_VK_MENU);
}

/* a key message for the script: handler at +2, kind 1 at +9, the key at +10 */
static int send_key(uint32_t handler, uintptr_t key)
{
    uint8_t rec[0x22];
    memset(rec, 0, sizeof rec);
    P(uint32_t, rec, 2) = handler;
    rec[9] = 1;
    P(uint32_t, rec, 10) = (uint32_t)key;
    return RtRunMsg(APP, rec);
}

/* (ours) the main keyboard's + and - do what the keypad's do (the game speed), for keyboards
 * without one */
static uintptr_t keypad_sign(uintptr_t key)
{
    return key == PLAT_VK_OEM_PLUS ? PLAT_VK_ADD : key == PLAT_VK_OEM_MINUS ? PLAT_VK_SUBTRACT : key;
}

static int in_map_rect(void)
{
    int x = I(int32_t, MOUSE_X), y = I(int32_t, MOUSE_Y);
    return I(int32_t, MAP_RECT) <= x && x < I(int32_t, MAP_RECT + 8) &&
           I(int32_t, MAP_RECT + 4) <= y && y < I(int32_t, MAP_RECT + 12);
}

/* 0x1005f8c3: the left button goes down: starts a drag box there (inside the map's part of
 * the screen), hiding the cursor sprite. 1 if taken */
int __stdcall drag_start(intptr_t pos)
{
    POINT pt = { (int16_t)pos, (int16_t)((uint32_t)pos >> 16) };
    RtMapPoint(APP, &pt);
    if (I(int32_t, MAP_RECT) < I(int32_t, MAP_RECT + 8) && !rc_contains((RECT *)(g_iso + MAP_RECT), pt.x, pt.y))
        return 0;
    if (IP(void *, CUR_SPRITE) && !I(int, DIRECTDRAW)) {
        SpriteEmptyQueue(IP(void *, ISO_HSL), IP(void *, CUR_SPRITE));
        RtRegisterCursorSprite(APP, 0);
        SpriteHide(IP(void *, ISO_HSL), IP(void *, CUR_SPRITE), 1);
    }
    I(int, DRAGGING) = 1;
    I(int32_t, DRAG_LAST) = pt.x;
    I(int32_t, DRAG_LAST + 4) = pt.y;
    I(int32_t, DRAG_ORIGIN) = pt.x;
    I(int32_t, DRAG_ORIGIN + 4) = pt.y;
    I(int32_t, DRAG_BOX + 8) = pt.x;
    I(int32_t, DRAG_BOX + 12) = pt.y;
    I(int32_t, DRAG_BOX) = pt.x;
    I(int32_t, DRAG_BOX + 4) = pt.y;
    return 1;
}

/* 0x1005fb7f: the drag ends: the box is erased and, unless `cancel` (Escape), ordered and
 * handed to the map's click handler and the script's handler. 1 if a drag was going on */
int __stdcall drag_end(int cancel)
{
    if (!I(int, DRAGGING))
        return 0;
    if (I(int, DIRECTDRAW))
        RtDirectDrawRect(APP, 0, 0, 0, 0);
    I(int, DRAGGING) = 0;
    if (IP(void *, CUR_SPRITE) && !I(int, DIRECTDRAW))
        IsoSetMouseCursorState(g_iso, I(uint32_t, MOUSE_OP), 1);
    if (!cancel) {
        for (int k = 0; k < 2; k++) {
            int32_t *lo = &I(int32_t, DRAG_BOX + 4 * k), *hi = &I(int32_t, DRAG_BOX + 8 + 4 * k);
            if (*hi < *lo) {
                int32_t t = *lo;
                *lo = *hi;
                *hi = t;
            }
        }
        for (int k = 0; k < 4; k++)
            I(int32_t, 0xbf2c + 4 * k) = I(int32_t, DRAG_BOX + 4 * k);
        map_left_click(); /* (ours: map_click, the double click and the modern buttons) */
        if (I(uint32_t, DRAG_HANDLER)) {
            uint8_t rec[0x22];
            memset(rec, 0, sizeof rec);
            P(uint32_t, rec, 2) = I(uint32_t, DRAG_HANDLER);
            for (int k = 0; k < 4; k++)
                P(uint32_t, rec, 10 + 4 * k) = I(uint32_t, DRAG_BOX + 4 * k);
            P(uint32_t, rec, 0x1a) = I(uint32_t, KEY_CTRL);
            P(uint32_t, rec, 0x1e) = I(uint32_t, KEY_SHIFT);
            rec[9] = 6;
            RtRunMsg(APP, rec);
        }
    }
    return 1;
}

/* 0x1005fe4b: the mouse moves during a drag: the box follows (kept to the map's part of the
 * screen), or moves as a whole while the right button is down. Returns 1 */
int __stdcall drag_move(intptr_t pos)
{
    POINT pt = { (int16_t)pos, (int16_t)((uint32_t)pos >> 16) };
    RtMapPoint(APP, &pt);
    if (I(int32_t, MAP_RECT) < I(int32_t, MAP_RECT + 8)) {
        if (pt.x < I(int32_t, MAP_RECT))
            pt.x = I(int32_t, MAP_RECT);
        if (pt.y < I(int32_t, MAP_RECT + 4))
            pt.y = I(int32_t, MAP_RECT + 4);
        if (I(int32_t, MAP_RECT + 8) < pt.x)
            pt.x = I(int32_t, MAP_RECT + 8);
        if (I(int32_t, MAP_RECT + 12) < pt.y)
            pt.y = I(int32_t, MAP_RECT + 12);
    }
    if (!I(int, RIGHT_DOWN)) {
        I(int32_t, DRAG_BOX + 8) = pt.x;
        I(int32_t, DRAG_BOX + 12) = pt.y;
    } else {
        int dx = pt.x - I(int32_t, DRAG_LAST), dy = pt.y - I(int32_t, DRAG_LAST + 4);
        I(int32_t, DRAG_ORIGIN) += dx;
        I(int32_t, DRAG_ORIGIN + 4) += dy;
        I(int32_t, DRAG_BOX) += dx;
        I(int32_t, DRAG_BOX + 8) += dx;
        I(int32_t, DRAG_BOX + 4) += dy;
        I(int32_t, DRAG_BOX + 12) += dy;
    }
    I(int32_t, DRAG_LAST) = pt.x;
    I(int32_t, DRAG_LAST + 4) = pt.y;
    if (I(int, DIRECTDRAW) &&
        (I(int32_t, DRAG_BOX + 8) != I(int32_t, DRAG_BOX) || I(int32_t, DRAG_BOX + 12) != I(int32_t, DRAG_BOX + 4)))
        RtDirectDrawRect(APP, I(int, DRAG_BOX), I(int, DRAG_BOX + 4), I(int, DRAG_BOX + 8), I(int, DRAG_BOX + 12));
    return 1;
}

/* the right button comes up over the map: selects the unit under the mouse and opens the
 * popup menu for it, or leaves the selection mode */
static int right_click_popup(void)
{
    int player = I(int32_t, ISO_LOCAL_PLAYER);
    uint32_t id = I(uint16_t, MOUSE_UNIT);
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    int selectable = unit_selectable(id);
    int open = 1;
    uint32_t category = (id && u) ? unit_category(id) : 0;
    int others = 0;
    for (int p = 0; p < I(int32_t, 0x1b1f); p++)
        if (I(int32_t, ISO_LOCAL_PLAYER) != p && I(int32_t, ISO_SELECTED_N + p * 4)) {
            others = 1;
            break;
        }
    int foreign = category && u && P(uint8_t, u, 0x14) != I(uint32_t, ISO_LOCAL_PLAYER);
    int quick = iso_time_ms() - I(uint32_t, RIGHT_DOWN_AT) < I(uint32_t, POPUP_DELAY);
    int count = I(int32_t, ISO_SELECTED_N + player * 4);
    int op = I(int32_t, MOUSE_OP);
    if (!I(int, POPUP_ENABLED) || I(uint8_t, 0x17d) || foreign || (!category && (others || quick || count)) ||
        (category && !selectable) || op == 6 || op == 10 || op == 8 || op == 99 || I(int, 0xc303))
        open = 0;
    if ((!category && (others || count)) || (id && u && !P(uint8_t, u, 0x2e) && selectable)) {
        for (int p = 0; p < I(int32_t, 0x1b1f); p++)
            selection_clear(p);
        count = 0;
    }
    if (I(int, POPUP_ENABLED) && id && u && !P(uint8_t, u, 0x2e) && selectable && !foreign) {
        player = I(int32_t, ISO_LOCAL_PLAYER);
        IP(uint16_t *, ISO_SELECTED + player * 4)[count] = (uint16_t)id;
        I(int32_t, ISO_SELECTED_N + I(int32_t, ISO_LOCAL_PLAYER) * 4)++;
        P(uint8_t, u, 0x2e) = 1;
        unit_health_bar(id, 0);
    }
    if (!open) {
        IsoActivateSelectionMode(g_iso, 0, 0, 0);
        return 0;
    }
    popup_menu_open(I(int32_t, ISO_SCROLL_X) + I(int32_t, MOUSE_X), I(int32_t, ISO_SCROLL_Y) + I(int32_t, MOUSE_Y),
                    id, (int)category);
    DebugStr("Popup for type = %d, slot = %d", category, id & 0xffff);
    return 1;
}

/* 0x1005e5e0: the game window's message handler */
static intptr_t window_proc(PlatWindow wnd, uint32_t msg, uintptr_t wp, intptr_t lp)
{
    PlatMsg m;
    int taken = 0;

    if (editor_key(msg, wp)) /* (ours) the map editor's name field */
        return 0;
    if (msg == PLAT_WM_CHAR && I(int, 0x14c)) {
        iso_debug_print(0x1a, (const char *)ORIG_PTR(0x1013f800));
        return 0;
    }
    if (msg == PLAT_WM_MOUSEMOVE) {
        while (plat_msg_peek(&m, NULL, PLAT_WM_MOUSEMOVE, PLAT_WM_MOUSEMOVE, PLAT_PEEK_REMOVE))
            lp = m.lp;
        if (wp & (PLAT_MK_SHIFT | PLAT_MK_CONTROL)) {
            /* drop the key presses waiting, up to the first digit, letter or 0x1b-0x2f */
            while (plat_msg_peek(&m, NULL, PLAT_WM_KEYDOWN, PLAT_WM_KEYDOWN, 0) &&
                   (m.wp < 0x30 || m.wp > 0x39) && (m.wp < 0x41 || m.wp > 0x7a) &&
                   (m.wp < 0x1b || m.wp > 0x2f))
                plat_msg_peek(&m, NULL, PLAT_WM_KEYDOWN, PLAT_WM_KEYDOWN, PLAT_PEEK_REMOVE);
            if (wp & PLAT_MK_CONTROL)
                I(uint32_t, KEY_CTRL) = 1;
            if (wp & PLAT_MK_SHIFT)
                I(uint32_t, KEY_SHIFT) = 1;
        }
        if (key_down(PLAT_VK_MENU)) {
            while (plat_msg_peek(&m, NULL, PLAT_WM_SYSKEYDOWN, PLAT_WM_SYSKEYDOWN, PLAT_PEEK_REMOVE))
                ;
            I(uint32_t, KEY_ALT) = 1;
        }
    }
    if (I(uint8_t, 0xd90c) || !I(int, 0x1960) || !I(int, ISO_HAVE_SPRITES)) {
        read_modifiers();
        if ((msg == PLAT_WM_SYSKEYDOWN || msg == PLAT_WM_SYSKEYUP) && wp == PLAT_VK_F10)
            return 0;
        int f4 = (msg == PLAT_WM_SYSKEYDOWN || msg == PLAT_WM_SYSKEYUP) && wp == PLAT_VK_F4;
        if (f4 || (msg == PLAT_WM_CHAR && I(int, 0x124))) {
            send_key(f4 ? I(uint32_t, 0xe094) : I(uint32_t, 0xa1a), wp);
            return 0;
        }
        if (msg == PLAT_WM_KEYDOWN && wp == PLAT_VK_PAUSE)
            return 0;
        if (!I(int, ISO_HAVE_SPRITES) && EDITPATH_GetEditMode())
            editpath_message(msg, wp, lp);
        if (!I(int, HANDLE_MOUSE) || I(int, ISO_HAVE_SPRITES))
            return plat_window_call_proc(I(PlatWndProc, OLD_PROC), wnd, msg, wp, lp);
    }

    taken = 0;
    switch (msg) {
    case PLAT_WM_KEYDOWN: case PLAT_WM_KEYUP: case PLAT_WM_SYSKEYDOWN: case PLAT_WM_SYSKEYUP:
    case PLAT_WM_LBUTTONDOWN: case PLAT_WM_RBUTTONDOWN:
        goto modifiers;
    case PLAT_WM_LBUTTONUP: case PLAT_WM_RBUTTONUP:
        if (I(int, ISO_HAVE_SPRITES) && I(int, POPUP_SHOWN)) {
            POINT pt = { (int16_t)lp, (int16_t)((uint32_t)lp >> 16) };
            RtMapPoint(APP, &pt);
            int x = I(int32_t, ISO_SCROLL_X) + pt.x, y = I(int32_t, ISO_SCROLL_Y) + pt.y;
            if (x < I(int32_t, POPUP_RECT) || I(int32_t, POPUP_RECT + 8) <= x || y < I(int32_t, POPUP_RECT + 4) ||
                I(int32_t, POPUP_RECT + 12) <= y) {
                IsoHidePopupMenu(g_iso);
            } else {
                uint32_t item = IsoBrowsePopupMenuC(g_iso, x, y, 1);
                if (msg == PLAT_WM_LBUTTONUP && item != 0xfffffffe && item != 0xffffffff) {
                    IsoProcessAction(g_iso, (int)item);
                    IsoHidePopupMenu(g_iso);
                }
            }
            taken = 1;
        }
        goto modifiers;
    default:
        goto dispatch;
    }
modifiers:
    if (msg == PLAT_WM_RBUTTONDOWN)
        I(uint32_t, RIGHT_DOWN_AT) = iso_time_ms();
    read_modifiers();
dispatch:
    if (msg == PLAT_WM_KEYDOWN || msg == PLAT_WM_KEYUP) {
        if (I(uint8_t, 0x180) && I(int, 0x148)) {
            /* the host's Escape: everyone still playing (bit 9) and in (bit 0 or 2), not out
             * (bit 3), is asked to leave */
            if (wp == PLAT_VK_ESCAPE && I(int, 0x148)) {
                for (int p = 0; p < I(int32_t, 0x1b1f); p++) {
                    uint16_t f = I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7);
                    if ((f >> 9 & 1) && ((f & 1) || (f >> 2 & 1)) && !(f >> 3 & 1))
                        I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc5) = 1;
                }
                if (I(int, 0x1af1))
                    I(int, 0x1b09) = 1;
            }
        } else {
            if (wp == PLAT_VK_ESCAPE)
                taken = drag_end(1);
            if (msg == PLAT_WM_KEYDOWN && wp == PLAT_VK_PAUSE && !I(int, 0xa1e))
                return 0;
            if ((msg == PLAT_WM_KEYDOWN && I(int, 0xa1e) && !I(int, 0x124)) || (msg == PLAT_WM_KEYUP && wp == PLAT_VK_SNAPSHOT)) {
                if ((!I(uint8_t, 0x17e) || wp == PLAT_VK_PAUSE) && (!I(uint8_t, 0x180) || wp == PLAT_VK_ESCAPE))
                    send_key(I(uint32_t, 0xa1e), keypad_sign(wp));
                taken = 1;
            }
        }
    } else if (msg == PLAT_WM_SYSKEYDOWN && wp != PLAT_VK_MENU) {
        I(uint32_t, KEY_ALT) = 1;
        if (I(int, 0xa1e)) {
            if (!I(uint8_t, 0x17e))
                send_key(I(uint32_t, 0xa1e), keypad_sign(wp));
            taken = 1;
            I(uint32_t, KEY_ALT) = 0;
        }
    } else if (msg == PLAT_WM_SYSKEYUP) {
        I(uint32_t, KEY_ALT) = 0;
    } else if (msg == PLAT_WM_RBUTTONDOWN) {
        I(int, RIGHT_DOWN) = 1;
    } else if (msg == PLAT_WM_RBUTTONUP) {
        I(int, RIGHT_DOWN) = 0;
        if (!taken && in_map_rect() && editor_right_click())
            taken = 1;
        if (!taken && in_map_rect() && I(int, ISO_HAVE_SPRITES) && !I(int, POPUP_SHOWN)) {
            /* (ours) the modern buttons: a short right click orders the selection; a longer
             * press, or one without a selection, is the original's (the popup menu) */
            if (mouse_buttons_modern() && !I(int, DRAGGING) &&
                iso_time_ms() - I(uint32_t, RIGHT_DOWN_AT) < I(uint32_t, POPUP_DELAY) && map_right_click())
                taken = 1;
            else
                taken = right_click_popup();
        }
    } else if (msg == PLAT_WM_LBUTTONDOWN && I(int, HANDLE_MOUSE) && !I(int, POPUP_SHOWN)) {
        taken = drag_start(lp);
    } else {
        if (msg == PLAT_WM_MOUSEMOVE && I(int, CUR_ENABLED) && IP(void *, CUR_SPRITE)) {
            POINT pt = { (int16_t)lp, (int16_t)((uint32_t)lp >> 16) };
            if (I(int32_t, ISO_VIEW_H) <= pt.y)
                IsoHideBeaconDirections(g_iso);
            RtMapPoint(APP, &pt);
            I(int32_t, MOUSE_X) = pt.x;
            I(int32_t, MOUSE_Y) = pt.y;
            SpriteSetPosition(IP(void *, ISO_HSL), IP(void *, CUR_SPRITE), I(int32_t, MOUSE_X), I(int32_t, MOUSE_Y), 0);
            if (I(int, POPUP_SHOWN))
                IsoBrowsePopupMenuC(g_iso, I(int32_t, ISO_SCROLL_X) + I(int32_t, MOUSE_X),
                                   I(int32_t, ISO_SCROLL_Y) + I(int32_t, MOUSE_Y), 0);
        }
        if (!I(int, DRAGGING)) {
            if (!taken && I(int, 0x134) && msg == PLAT_WM_LBUTTONUP && in_map_rect())
                IP(click_hook, 0xc303)(
                    I(uint32_t, 0xc30f), I(int32_t, MOUSE_X), I(int32_t, MOUSE_Y), I(uint32_t, 0xc307),
                    I(uint32_t, 0xc30b), 0);
        } else if (msg == PLAT_WM_MOUSEMOVE) {
            taken = drag_move(lp);
        } else if (msg == PLAT_WM_LBUTTONUP) {
            taken = drag_end(taken);
        }
        if (msg == PLAT_WM_CHAR && I(int, 0x124))
            send_key(I(uint32_t, 0xa1a), wp);
    }
    if (!taken)
        return plat_window_call_proc(I(PlatWndProc, OLD_PROC), wnd, msg, wp, lp);
    return 0;
}

/* (ours) the game window's message handler with the keys of [Keys] (keys.c): in a game,
 * unless text is typed, a key message is handed on as the key it stands for, with that
 * key's modifiers in the game's own (read_modifiers gives those while it is handled; Alt
 * without Ctrl makes it a system key, as Windows does); a key made to do nothing is
 * dropped */
intptr_t PLAT_CALL iso_window_proc(PlatWindow wnd, uint32_t msg, uintptr_t wp, intptr_t lp)
{
    int key = msg == PLAT_WM_KEYDOWN || msg == PLAT_WM_KEYUP || msg == PLAT_WM_SYSKEYDOWN || msg == PLAT_WM_SYSKEYUP;
    if (!key || !I(int, 0xa1e) || I(int, 0x124) || wp > 0xff)
        return window_proc(wnd, msg, wp, lp);
    int down = msg == PLAT_WM_KEYDOWN || msg == PLAT_WM_SYSKEYDOWN;
    uint32_t vk = (uint32_t)wp, mods = (key_down(PLAT_VK_SHIFT) ? KEYS_SHIFT : 0) |
                                       (key_down(PLAT_VK_CONTROL) ? KEYS_CTRL : 0) | (key_down(PLAT_VK_MENU) ? KEYS_ALT : 0);
    uint32_t to = 0;
    int r = keys_translate(down, mods, &vk, &to);
    if (r < 0)
        return 0;
    if (!r)
        return window_proc(wnd, msg, wp, lp);
    int sys = (to & KEYS_ALT) && !(to & KEYS_CTRL);
    msg = down ? (sys ? PLAT_WM_SYSKEYDOWN : PLAT_WM_KEYDOWN) : (sys ? PLAT_WM_SYSKEYUP : PLAT_WM_KEYUP);
    g_forced = 0x100 | to;
    read_modifiers();
    intptr_t res = window_proc(wnd, msg, vk, lp);
    g_forced = 0;
    read_modifiers();
    return res;
}
