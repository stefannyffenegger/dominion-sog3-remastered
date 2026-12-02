/* windowcheck.exe: the platform layer's window, messages and clipboard (platform.h,
 * subsystem 5) against what the modules did with Windows before. Run under Wine. */
#include <windows.h>
#include "platform.h"

static int g_bad;
/* to the console and to windowcheck.log (in Wine's virtual desktop there is no console) */
static void say(const char *s)
{
    DWORD done;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s, (DWORD)lstrlenA(s), &done, NULL);
    HANDLE f = CreateFileA("windowcheck.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        WriteFile(f, s, (DWORD)lstrlenA(s), &done, NULL);
        CloseHandle(f);
    }
}
static void check(int ok, const char *what)
{
    say("  ");
    say(what);
    say("\n");
    if (!ok) {
        say("  FAILED: ");
        say(what);
        say("\n");
        g_bad++;
    }
}

static uint32_t g_seen[8], g_seen_n, g_chained;
static intptr_t PLAT_CALL base_proc(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp)
{
    if (msg >= PLAT_WM_USER && g_seen_n < 8)
        g_seen[g_seen_n++] = msg;
    if (msg == PLAT_WM_USER + 9)
        return (intptr_t)(wp + (uintptr_t)lp);
    return plat_window_default(w, msg, wp, lp);
}
static PlatWndProc g_old;
static intptr_t PLAT_CALL hook_proc(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp)
{
    if (msg == PLAT_WM_USER + 9)
        g_chained++;
    return plat_window_call_proc(g_old, w, msg, wp, lp);
}

void __stdcall check_entry(void)
{
    say("window and messages\n");
    check(plat_window_class(base_proc, NULL) != 0, "class");
    PlatWindow w = plat_window_create("windowcheck", 320, 200);
    check(w != NULL && plat_window_exists(w), "window");
    PlatRect r;
    check(plat_window_client_rect(w, &r) && r.right == 320 && r.bottom == 200, "client rect");
    PlatPoint p = {10, 20};
    plat_window_to_screen(w, &p);
    plat_window_from_screen(w, &p);
    check(p.x == 10 && p.y == 20, "screen points");
    check(plat_msg_send(w, PLAT_WM_USER + 9, 2, 3) == 5, "send");
    g_old = plat_window_set_proc(w, hook_proc);
    check(plat_msg_send(w, PLAT_WM_USER + 9, 4, 5) == 9 && g_chained == 1, "chained procedure");
    check(plat_window_set_proc(w, g_old) == hook_proc, "procedure back");
    /* posted messages: peeked in order, filtered by range, removed or left */
    PlatMsg m;
    while (plat_msg_peek(&m, w, 0, 0, PLAT_PEEK_REMOVE)) /* (dispatched: WM_PAINT stays until painted) */
        DispatchMessageA((MSG *)&m);
    plat_msg_post(w, PLAT_WM_USER + 1, 11, 12);
    plat_msg_post(w, PLAT_WM_USER + 2, 21, 22);
    plat_msg_post(w, PLAT_WM_USER + 1, 31, 32);
    check(plat_msg_peek(&m, w, PLAT_WM_USER + 2, PLAT_WM_USER + 2, 0) && m.msg == PLAT_WM_USER + 2 && m.wp == 21 &&
              m.lp == 22 && m.window == w,
          "peek a range, leaving it");
    check(plat_msg_peek(&m, w, PLAT_WM_USER + 1, PLAT_WM_USER + 1, PLAT_PEEK_REMOVE) && m.wp == 11, "first in order");
    check(plat_msg_peek(&m, NULL, PLAT_WM_USER + 1, PLAT_WM_USER + 1, PLAT_PEEK_REMOVE) && m.wp == 31, "any window");
    check(!plat_msg_peek(&m, w, PLAT_WM_USER + 1, PLAT_WM_USER + 1, PLAT_PEEK_REMOVE), "none left");
    check(plat_msg_peek(&m, w, PLAT_WM_USER, PLAT_WM_USER + 0x10, PLAT_PEEK_REMOVE) && m.msg == PLAT_WM_USER + 2,
          "the other one still there");
    DispatchMessageA((MSG *)&m);
    check(g_seen_n >= 2 && g_seen[g_seen_n - 1] == PLAT_WM_USER + 2, "dispatched to the procedure");

    say("clipboard\n");
    char buf[16];
    plat_clipboard_set_text(w, "127.0.0.1");
    check(plat_clipboard_get_text(w, buf, sizeof buf) == 9 && !lstrcmpA(buf, "127.0.0.1"), "round trip");
    plat_clipboard_set_text(w, "0123456789abcdefghij");
    check(plat_clipboard_get_text(w, buf, sizeof buf) == 15 && !lstrcmpA(buf, "0123456789abcde"), "cut to the buffer");
    /* text another program put there */
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, 6);
    lstrcpyA(GlobalLock(h), "hello");
    GlobalUnlock(h);
    OpenClipboard((HWND)w);
    EmptyClipboard();
    SetClipboardData(CF_TEXT, h);
    CloseClipboard();
    check(plat_clipboard_get_text(w, buf, sizeof buf) == 5 && !lstrcmpA(buf, "hello"), "another program's text");

    plat_window_destroy(w);
    check(!plat_window_exists(w), "destroyed");
    say(g_bad ? "FAILED\n" : "passed\n");
    ExitProcess(g_bad != 0);
}
