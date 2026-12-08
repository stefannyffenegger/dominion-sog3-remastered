/* Our dominion.exe: the launcher, as the original's (step 3b, docs/STEP3B_NATIVE.md).
 *
 * It starts the engine and runs the message loop. Only one copy of the game runs: if a game
 * window (class "VIEW_CLASS") exists, it is brought forward instead. Between messages the
 * game's own service routine runs (RtGetGameInfo), or else the engine's (RtService);
 * mouse moves are merged, so only the newest is delivered. The engine finds the scripts by
 * this program's name (dominion.exe -> dominion.bin), so the name must stay. No C library:
 * the entry point does what the original's C start-up did for WinMain (the command line
 * after the program's name). */
#include <windows.h>
#include "rtlib32.h"

uint32_t __cdecl RtStartup(HMODULE module, uint32_t arg, LPCSTR cmdline);
uint32_t __cdecl RtFree(void *app);
void __cdecl RtService(void *app);

static void *g_app;

/* the message loop; its result is the WM_QUIT's wParam */
static int run(void)
{
    MSG msg;
    for (;;) {
        if (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_MOUSEMOVE)
                while (PeekMessageA(&msg, NULL, WM_MOUSEMOVE, WM_MOUSEMOVE, PM_REMOVE))
                    ;
            if (msg.message == WM_QUIT)
                return (int)msg.wParam;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        } else {
            RtGameInfo *info = RtGetGameInfo(g_app);
            if (info && info->hook)
                PTR32_GET(RtGameHook, info->hook)(PTR32_GET(void *, info->ctx));
            else
                RtService(g_app);
        }
    }
}

static int launch(HINSTANCE inst, HINSTANCE prev, LPSTR cmdline)
{
    int result = 1;
    HWND running = NULL;
    if (!prev && (running = FindWindowA("VIEW_CLASS", NULL)) != NULL) {
        SetActiveWindow(running);
        return result;
    }
    g_app = (void *)(uintptr_t)RtStartup(inst, (uint32_t)(uintptr_t)prev, cmdline);
    result = g_app && run() ? 1 : 0;
    RtFree(g_app);
    return result;
}

/* the command line after the program's name (quoted or not) and the blanks after it */
static LPSTR after_program_name(LPSTR p)
{
    if (*p == '"') {
        for (p++; *p && *p != '"'; p++)
            ;
        if (*p == '"')
            p++;
    } else {
        while (*p > ' ')
            p++;
    }
    while (*p && *p <= ' ')
        p++;
    return p;
}

#include "crashlog.h"

void __stdcall launcher_entry(void)
{
    crash_log_install();
    /* the original's C start-up sets the x87 precision to 53 bits (__setdefaultprecision) */
    uint16_t cw;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    cw = (uint16_t)((cw & ~0x0300u) | 0x0200u);
    __asm__ volatile("fldcw %0" : : "m"(cw));
    ExitProcess((UINT)launch(GetModuleHandleA(NULL), NULL, after_program_name(GetCommandLineA())));
}
