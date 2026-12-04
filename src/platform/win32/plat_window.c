/* The window, messages and input (../platform.h) on Windows: each function is the call the
 * modules made before. A PlatWindow is the HWND, a PlatCursor the HCURSOR, a PlatIcon the
 * HICON; the numbers (messages, keys, flags) are Windows' own, checked below. */
#include <windows.h>
#include "platform.h"

#define SAME(a, b) _Static_assert((a) == (b), #a)
SAME(PLAT_WM_DESTROY, WM_DESTROY); SAME(PLAT_WM_SIZE, WM_SIZE); SAME(PLAT_WM_ACTIVATE, WM_ACTIVATE);
SAME(PLAT_WM_PAINT, WM_PAINT); SAME(PLAT_WM_CLOSE, WM_CLOSE); SAME(PLAT_WM_QUIT, WM_QUIT);
SAME(PLAT_WM_GETTEXT, WM_GETTEXT); SAME(PLAT_WM_WININICHANGE, WM_WININICHANGE);
SAME(PLAT_WM_ACTIVATEAPP, WM_ACTIVATEAPP); SAME(PLAT_WM_SETCURSOR, WM_SETCURSOR);
SAME(PLAT_WM_WINDOWPOSCHANGED, WM_WINDOWPOSCHANGED); SAME(PLAT_WM_NCPAINT, WM_NCPAINT);
SAME(PLAT_WM_NCACTIVATE, WM_NCACTIVATE); SAME(PLAT_WM_KEYDOWN, WM_KEYDOWN); SAME(PLAT_WM_KEYUP, WM_KEYUP);
SAME(PLAT_WM_CHAR, WM_CHAR); SAME(PLAT_WM_SYSKEYDOWN, WM_SYSKEYDOWN); SAME(PLAT_WM_SYSKEYUP, WM_SYSKEYUP);
SAME(PLAT_WM_SYSCOMMAND, WM_SYSCOMMAND); SAME(PLAT_WM_MOUSEMOVE, WM_MOUSEMOVE);
SAME(PLAT_WM_LBUTTONDOWN, WM_LBUTTONDOWN); SAME(PLAT_WM_LBUTTONUP, WM_LBUTTONUP);
SAME(PLAT_WM_LBUTTONDBLCLK, WM_LBUTTONDBLCLK); SAME(PLAT_WM_RBUTTONDOWN, WM_RBUTTONDOWN);
SAME(PLAT_WM_RBUTTONUP, WM_RBUTTONUP); SAME(PLAT_WM_MBUTTONDOWN, WM_MBUTTONDOWN);
SAME(PLAT_WM_QUERYNEWPALETTE, WM_QUERYNEWPALETTE); SAME(PLAT_WM_PALETTECHANGED, WM_PALETTECHANGED);
SAME(PLAT_WM_JOY1MOVE, MM_JOY1MOVE); SAME(PLAT_WM_JOY2MOVE, MM_JOY2MOVE);
SAME(PLAT_WM_JOY1BUTTONDOWN, MM_JOY1BUTTONDOWN); SAME(PLAT_WM_JOY2BUTTONDOWN, MM_JOY2BUTTONDOWN);
SAME(PLAT_WM_JOY1BUTTONUP, MM_JOY1BUTTONUP); SAME(PLAT_WM_JOY2BUTTONUP, MM_JOY2BUTTONUP);
SAME(PLAT_WM_USER, WM_USER); SAME(PLAT_SIZE_MAXIMIZED, SIZE_MAXIMIZED); SAME(PLAT_SC_CLOSE, SC_CLOSE);
SAME(PLAT_SC_PREVWINDOW, SC_PREVWINDOW); SAME(PLAT_SC_RESTORE, SC_RESTORE); SAME(PLAT_SC_TASKLIST, SC_TASKLIST);
SAME(PLAT_SC_SCREENSAVE, SC_SCREENSAVE); SAME(PLAT_MK_SHIFT, MK_SHIFT); SAME(PLAT_MK_CONTROL, MK_CONTROL);
SAME(PLAT_VK_TAB, VK_TAB); SAME(PLAT_VK_SHIFT, VK_SHIFT); SAME(PLAT_VK_CONTROL, VK_CONTROL);
SAME(PLAT_VK_MENU, VK_MENU); SAME(PLAT_VK_PAUSE, VK_PAUSE); SAME(PLAT_VK_ESCAPE, VK_ESCAPE);
SAME(PLAT_VK_PRIOR, VK_PRIOR); SAME(PLAT_VK_NEXT, VK_NEXT); SAME(PLAT_VK_END, VK_END); SAME(PLAT_VK_HOME, VK_HOME);
SAME(PLAT_VK_LEFT, VK_LEFT); SAME(PLAT_VK_UP, VK_UP); SAME(PLAT_VK_RIGHT, VK_RIGHT); SAME(PLAT_VK_DOWN, VK_DOWN);
SAME(PLAT_VK_SNAPSHOT, VK_SNAPSHOT); SAME(PLAT_VK_DELETE, VK_DELETE); SAME(PLAT_VK_F4, VK_F4);
SAME(PLAT_VK_F10, VK_F10); SAME(PLAT_SHOW_HIDE, SW_HIDE); SAME(PLAT_SHOW_NORMAL, SW_SHOWNORMAL);
SAME(PLAT_SHOW_MAXIMIZED, SW_MAXIMIZE); SAME(PLAT_SHOW, SW_SHOW); SAME(PLAT_PEEK_REMOVE, PM_REMOVE);
SAME(PLAT_PEEK_NOYIELD, PM_NOYIELD); SAME(PLAT_CURSOR_ARROW, (uintptr_t)IDC_ARROW);
SAME(PLAT_CURSOR_WAIT, (uintptr_t)IDC_WAIT);
_Static_assert(sizeof(PlatMsg) == sizeof(MSG) && sizeof(PlatPoint) == sizeof(POINT) && sizeof(PlatRect) == sizeof(RECT) &&
               sizeof(PlatJoyPos) == sizeof(JOYINFO), "layouts");

#define HW(w) ((HWND)(w))
#define CLASS "VIEW_CLASS" /* the original's; another living wallpaper is found by it */

static HINSTANCE self(void)
{
    HMODULE m = NULL;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (const char *)(void *)self, &m);
    return m;
}

int plat_window_class(PlatWndProc proc, PlatIcon icon)
{
    WNDCLASSA wc;
    HINSTANCE inst = self();
    if (GetClassInfoA(inst, CLASS, &wc))
        UnregisterClassA(CLASS, inst);
    wc = (WNDCLASSA){0};
    wc.style = CS_VREDRAW | CS_HREDRAW | CS_OWNDC;
    wc.lpfnWndProc = (WNDPROC)(void *)proc;
    wc.hInstance = inst;
    wc.hIcon = (HICON)icon;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = CLASS;
    wc.hbrBackground = GetStockObject(BLACK_BRUSH);
    return RegisterClassA(&wc);
}

PlatWindow plat_window_create(const char *title, int w, int h)
{
    return (PlatWindow)CreateWindowExA(WS_EX_APPWINDOW, CLASS, title, WS_POPUP | WS_VISIBLE, 0, 0, w, h, NULL, NULL,
                                       self(), NULL);
}

void plat_window_destroy(PlatWindow w) { DestroyWindow(HW(w)); }
int plat_window_exists(PlatWindow w) { return IsWindow(HW(w)); }
int plat_window_visible(PlatWindow w) { return IsWindowVisible(HW(w)); }
int plat_window_minimized(PlatWindow w) { return IsIconic(HW(w)); }
void plat_window_show(PlatWindow w, int how) { ShowWindow(HW(w), how); }
void plat_window_set_title(PlatWindow w, const char *title) { SetWindowTextA(HW(w), title); }
void plat_window_topmost(PlatWindow w) { SetWindowPos(HW(w), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); }

void plat_window_double_clicks(PlatWindow w)
{
    SetClassLongA(HW(w), GCL_STYLE, GetClassLongA(HW(w), GCL_STYLE) | CS_DBLCLKS);
}

int plat_window_client_rect(PlatWindow w, PlatRect *r) { return GetClientRect(HW(w), (RECT *)r); }
void plat_window_to_screen(PlatWindow w, PlatPoint *p) { ClientToScreen(HW(w), (POINT *)p); }
void plat_window_from_screen(PlatWindow w, PlatPoint *p) { ScreenToClient(HW(w), (POINT *)p); }
PlatWindow plat_window_foreground(void) { return (PlatWindow)GetForegroundWindow(); }
PlatWindow plat_window_active(void) { return (PlatWindow)GetActiveWindow(); }

void plat_window_bring_front(PlatWindow w)
{
    ShowWindow(HW(w), SW_SHOWNORMAL);
    SetActiveWindow(HW(w));
    SetForegroundWindow(HW(w));
    SetFocus(HW(w));
}

PlatWndProc plat_window_set_proc(PlatWindow w, PlatWndProc proc)
{
    return (PlatWndProc)(uintptr_t)SetWindowLongA(HW(w), GWL_WNDPROC, (LONG)(uintptr_t)(void *)proc);
}

intptr_t plat_window_call_proc(PlatWndProc proc, PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp)
{
    return CallWindowProcA((WNDPROC)(void *)proc, HW(w), msg, wp, lp);
}

intptr_t plat_window_default(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp)
{
    return DefWindowProcA(HW(w), msg, wp, lp);
}

int plat_msg_post(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp) { return PostMessageA(HW(w), msg, wp, lp); }
intptr_t plat_msg_send(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp) { return SendMessageA(HW(w), msg, wp, lp); }

int plat_msg_peek(PlatMsg *m, PlatWindow w, uint32_t first, uint32_t last, uint32_t flags)
{
    return PeekMessageA((MSG *)m, HW(w), first, last, flags);
}

void plat_msg_quit(int code) { PostQuitMessage(code); }

intptr_t plat_msg_dispatch(const PlatMsg *m)
{
    TranslateMessage((const MSG *)m);
    return DispatchMessageA((const MSG *)m);
}

int16_t plat_key_state(int vk) { return GetKeyState(vk); }
int16_t plat_key_now(int vk) { return GetAsyncKeyState(vk); }

void plat_mouse_pos(PlatPoint *p) { GetCursorPos((POINT *)p); }
void plat_mouse_move_to(int32_t x, int32_t y) { SetCursorPos(x, y); }
void plat_mouse_capture(PlatWindow w) { SetCapture(HW(w)); }
void plat_mouse_release(void) { ReleaseCapture(); }

PlatCursor plat_cursor_system(uint32_t id) { return (PlatCursor)LoadCursorA(NULL, MAKEINTRESOURCEA(id)); }

/* what LoadCursorA and LoadIconA did with a module: the group directory's best entry for the
 * system's size, made into a cursor or icon */
static HICON from_group(const uint8_t *image, uint32_t group_type, uint32_t type, uint32_t id, BOOL icon, int cx, int cy)
{
    BYTE *dir = (BYTE *)plat_image_resource(image, group_type, id, NULL);
    if (!dir)
        return NULL;
    int item = LookupIconIdFromDirectoryEx(dir, icon, cx, cy, LR_DEFAULTCOLOR);
    uint32_t size = 0;
    BYTE *bits = (BYTE *)plat_image_resource(image, type, (uint32_t)item, &size);
    return bits ? CreateIconFromResourceEx(bits, size, icon, 0x00030000, cx, cy, LR_DEFAULTCOLOR) : NULL;
}

PlatCursor plat_image_cursor(const uint8_t *image, uint32_t id)
{
    return (PlatCursor)from_group(image, 12, 1, id, FALSE, GetSystemMetrics(SM_CXCURSOR), GetSystemMetrics(SM_CYCURSOR));
}

PlatIcon plat_image_icon(const uint8_t *image, uint32_t id)
{
    return (PlatIcon)from_group(image, 14, 3, id, TRUE, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON));
}

PlatCursor plat_cursor_set(PlatCursor c) { return (PlatCursor)SetCursor((HCURSOR)c); }
PlatCursor plat_cursor_get(void) { return (PlatCursor)GetCursor(); }
int plat_cursor_show(int on) { return ShowCursor(on); }
void plat_cursor_destroy(PlatCursor c) { DestroyCursor((HCURSOR)c); }

int plat_joy_pos(int id, PlatJoyPos *p) { return (int)joyGetPos((UINT)id, (JOYINFO *)p); }
int plat_joy_capture(PlatWindow w, int id, uint32_t ms, int changed) { return (int)joySetCapture(HW(w), (UINT)id, ms, changed); }
void plat_joy_release(int id) { joyReleaseCapture((UINT)id); }

void plat_joy_calibrate(int id, uint32_t values[6])
{
    uint32_t out[6];
    HDRVR drv = OpenDriver(L"joystick", NULL, id);
    if (!drv)
        return;
    SendDriverMessage(drv, 0x902, (LPARAM)values, (LPARAM)out);
    CloseDriver(drv, 0, 0);
}

void plat_clipboard_set_text(PlatWindow w, const char *text)
{
    size_t n = 0;
    while (text[n++])
        ;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, n);
    if (!h)
        return;
    char *p = GlobalLock(h);
    for (size_t i = 0; i < n; i++)
        p[i] = text[i];
    GlobalUnlock(h);
    OpenClipboard(HW(w));
    SetClipboardData(CF_TEXT, h);
    CloseClipboard();
}

uint32_t plat_clipboard_get_text(PlatWindow w, char *buf, uint32_t n)
{
    uint32_t len = 0;
    OpenClipboard(HW(w));
    HANDLE h = GetClipboardData(CF_TEXT);
    if (h) {
        const char *p = GlobalLock(h);
        if (p && n) {
            while (p[len] && len + 1 < n) {
                buf[len] = p[len];
                len++;
            }
            buf[len] = 0;
        }
        GlobalUnlock(h);
    }
    CloseClipboard();
    return len;
}
