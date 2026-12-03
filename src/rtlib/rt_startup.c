/* Engine core, 0x1001d82a-0x1001e610: starting and shutting the engine down. RtStartup
 * (the game's first call) creates the state block, the window, the cursors and the
 * sound, sprite, resource and utility libraries, reads the engine's settings and
 * opens the game's resource file. Rewritten from the original. */
#include "rtcore.h"
#include "crt.h"
#include "rt.h"
#include "rt_startup.h"
#include "platform.h"
#include "strfmt.h"

typedef uint32_t U;
#define RU(off) R(U, off)

#define g_static_rt ((uint8_t *)ORIG_PTR(0x1007cef8)) /* the first state block */
#define g_static_used G(U, 0x1007ceec)
#define g_module G(HMODULE, 0x1007cef0)
#define RT_SIZE 0x9dd6

#define RT_WNDPROC 0x0c8c
#define RT_AUDIO 0x0c90
#define RT_CURSORS 0x0c9c       /* seven cursors: 0xc9c, 0xcb0, 0xcac, 0xcb4, 0xca8, 0xca4, 0xca0 */
#define RT_HRL 0x0cc4
#define RT_MODE 0x3dd3
#define RT_INPUT_TIMEOUT 0x3deb
#define RT_JOYSTICKS 0x3df3
#define RT_DROP_FRAMES 0x3dff
#define RT_INPUT_KIND 0x3e5b
#define RT_ON_EXIT 0x3e6f
#define RT_95CB 0x95cb
#define RT_ALLOW_DD 0x95cf
#define RT_ALT_TAB 0x95d0
#define RT_COMPONENT 0x95d6
#define RT_SCRIPT_DEBUG 0x95d8
#define RT_95DE 0x95de
#define RT_95E3 0x95e3
#define RT_95FE 0x95fe
#define RT_APP_NAME 0x9d56

static const U CURSOR_FIELDS[7] = {0xc9c, 0xcb0, 0xcac, 0xcb4, 0xca8, 0xca4, 0xca0};

/* 0x1001de3b: a cleared state block; the first one is static */
uint8_t *__cdecl rt_alloc(void)
{
    uint8_t *rt = g_static_used ? plat_heap_alloc(RT_SIZE, 0) : g_static_rt;
    g_static_used = 1;
    memset(rt, 0, RT_SIZE);
    return rt;
}

/* 0x1001da9a */
U __stdcall rt_block_free(uint8_t *rt)
{
    if (rt) {
        if (rt == g_static_rt)
            g_static_used = 0;
        else
            plat_heap_free(rt);
    }
    return 0;
}

/* 0x1001de97: hands joystick n's calibration from SYSTEM.INI (joycal0/joycal1) to the
 * joystick driver */
void __stdcall joystick_calibrate(int n)
{
    uint32_t v[6];
    char line[200], fmt[100];
    plat_ini_string("joystick.drv", n ? "joycal1" : "joycal0", "", line, sizeof line, "system.ini");
    str_copy(fmt, "%x %x %x %x %x %x");
    memset(v, 0, sizeof v); /* the original sent what was on the stack for numbers it couldn't read */
    crt_scan_hex(line, v, 6);
    plat_joy_calibrate(n, v);
}

/* 0x1001df85: the full-screen window, its DC and the engine's seven cursors */
U __stdcall window_create(U arg)
{
    if (!(uint16_t)(U)window_class_register((U)(arg)))
        return 0;
    PlatWindow w = plat_window_create((const char *)(g_rt + RT_APP_NAME), plat_screen_width(), plat_screen_height());
    R(PlatWindow, RT_HWND) = w;
    if (!w)
        return 0;
    /* the original kept the window's DC here (and set its stretch mode); since step 3b
     * nothing draws on it, and the field holds the window */
    R(PlatWindow, RT_DC) = w;
    for (int i = 0; i < 7; i++)
        R(PlatCursor, CURSOR_FIELDS[i]) = plat_image_cursor(g_orig, 0x3e9 + (uint32_t)i);
    for (int i = 0; i < 7; i++)
        if (!R(PlatCursor, CURSOR_FIELDS[i]))
            return 0;
    return 1;
}

/* 0x1001e1b6: sound, sprites (8 bits), resources, utilities, and the callbacks */
U __cdecl libraries_init(void)
{
    RU(RT_AUDIO) = (U)(uintptr_t)AudioInitLibrary((HWND)(uintptr_t)(RU(RT_HWND)), (uint32_t)(0x400));
    if (!RU(RT_AUDIO))
        return 0;
    RU(RT_DEPTH) = 8;
    RU(RT_HSL) = (U)(uintptr_t)SpriteInitLibrary(R(PlatWindow, RT_HWND), R(void *, RT_DC), (int)(RU(RT_DEPTH)));
    if (!RU(RT_HSL))
        return 0;
    RU(RT_HRL) = (U)(uintptr_t)ResInitLibrary((HMODULE)(uintptr_t)(g_module));
    if (!RU(RT_HRL))
        return 0;
    if (!(U)UtilsInitLibrary())
        return 0;
    SpriteSetMessageProc((uint8_t *)(uintptr_t)(RU(RT_HSL)), (uint32_t)((void *)script_message));
    SpriteSetMovieProc((uint8_t *)(uintptr_t)(RU(RT_HSL)), (uint32_t)((void *)movie_step));
    SpriteSetServiceProc((uint8_t *)(uintptr_t)(RU(RT_HSL)), (SpriteServiceFn)((void *)AudioService), (uint32_t)(RU(RT_AUDIO)));
    return 1;
}

/* RtInit (0x1001dae5): creates a state block and everything the engine needs. The
 * display is taken as a 256-color palette device (Phase 1a's "palette" patch, built
 * in). Script debug mode is always on: the Debug setting is read and then
 * overridden. */
uint8_t *__cdecl RtInit(U unused, U arg)
{
    (void)unused;
    g_rt = rt_alloc();
    if (!g_rt)
        return NULL;
    if (!plat_image_string((const uint8_t *)g_module, 200, (char *)(g_rt + RT_APP_NAME), 0x40) || !window_create(arg) || !libraries_init()) {
        if (RU(RT_HWND))
            plat_msg_send(R(PlatWindow, RT_HWND), PLAT_WM_CLOSE, 0, 0);
        g_rt = (uint8_t *)(uintptr_t)rt_block_free(g_rt);
        return g_rt;
    }
    LPCSTR app = (LPCSTR)(g_rt + RT_APP_NAME);
    R(uint8_t, RT_ALLOW_DD) = (uint8_t)plat_ini_int("DirectDraw", "AllowDirectDraw", 1, "DOMINION.INI");
    R(uint8_t, RT_ALLOW_DD) = 1; /* the windowed (GDI) mode was dropped in step 3b */
    plat_window_get_origin(R(PlatWindow, RT_HWND), (PlatPoint *)(g_rt + 0x36c7));
    R(uint8_t, RT_95CB) = (uint8_t)(U)AudioGetWaveDeviceInfo((uint8_t *)(uintptr_t)(RU(RT_AUDIO)), (uint32_t *)(uintptr_t)(0));
    R(uint8_t, RT_95FE) = 1;
    R(uint8_t, RT_BKG_SCROLLS) = R(uint8_t, RT_95FE);
    R(uint8_t, RT_PALETTE_DEVICE) = 1; /* original: (RASTERCAPS & RC_PALETTE) != 0 */
    R(uint8_t, RT_95DE) = R(uint8_t, RT_PALETTE_DEVICE) == 0;
    RU(RT_SCREEN_W) = plat_screen_caps(PLAT_CAPS_WIDTH);
    RU(RT_SCREEN_H) = plat_screen_caps(PLAT_CAPS_HEIGHT);
    R(uint8_t, RT_95CC) = plat_screen_width() < 0x281;
    R(uint8_t, RT_ALT_TAB) = (uint8_t)plat_ini_int(app, "AltTab", 0, "DOMINION.INI");
    R(uint8_t, RT_SCRIPT_DEBUG) = (uint8_t)plat_ini_int(app, "Debug", 0, "DOMINION.INI");
    R(uint8_t, RT_SCRIPT_DEBUG) = 1;
    RU(RT_JOYSTICKS) = plat_ini_int(app, "MaxJoySticks", 2, "DOMINION.INI");
    RU(RT_DROP_FRAMES) = plat_ini_int(app, "MaxDropFrames", 1, "DOMINION.INI");
    RU(RT_MODE) = 1;
    MemSetNotify(RU(RT_HWND));
    if (RU(RT_JOYSTICKS))
        joystick_calibrate(0);
    if (RU(RT_JOYSTICKS) > 1)
        joystick_calibrate(1);
    if (!R(uint8_t, RT_COMPONENT))
        joystick_capture();
    RU(RT_INPUT_TIMEOUT) = plat_ini_int("Input", "Timeout", 200, "DOMINION.INI");
    return g_rt;
}

/* RtFree (0x1001d82a): runs the exit handler, shuts the libraries down, destroys the
 * cursors and the window, and frees the state block */
U __cdecl RtFree(uint8_t *rt)
{
    g_rt = rt;
    if (RU(RT_HWND) && plat_window_exists(R(PlatWindow, RT_HWND)))
        plat_msg_send(R(PlatWindow, RT_HWND), PLAT_WM_CLOSE, 0, 0);
    if (R(uint8_t, RT_COMPONENT)) {
        if (RU(RT_ON_EXIT)) {
            uint8_t rec[0x22];
            memset(rec, 0, sizeof rec);
            P(U, rec, 2) = RU(RT_ON_EXIT);
            RU(RT_ON_EXIT) = 0;
            handler_record_run((const uint8_t *)(uintptr_t)(rec));
        }
        if (R(uint8_t, RT_95E3))
            joystick_release();
        flush_engine_messages();
        ResExitLibrary((uint32_t)(0));
        SpriteExitLibrary((uint8_t *)(uintptr_t)(RU(RT_HSL)));
        AudioExitLibrary((uint8_t *)(uintptr_t)(RU(RT_AUDIO)));
        for (int i = 0; i < 7; i++)
            if (RU(CURSOR_FIELDS[i]))
                plat_cursor_destroy(R(PlatCursor, CURSOR_FIELDS[i]));
        plat_window_destroy(R(PlatWindow, RT_HWND));
        RU(RT_HWND) = 0;
    }
    if (g_rt)
        plugins_free_dlls();
    g_rt = (uint8_t *)(uintptr_t)rt_block_free(g_rt);
    return (U)(uintptr_t)g_rt;
}

/* 0x1001e3e0: at least 256 colors (a message box otherwise) */
U __cdecl colors_check(void)
{
    int bits = plat_screen_caps(PLAT_CAPS_DEPTH);
    U n = 1;
    for (; bits && n < 0x200; n <<= 1)
        bits--;
    if (n < 0x101)
        n *= plat_screen_caps(PLAT_CAPS_PLANES);
    if (n <= 0xff)
        rt_message_box(NULL, 0x65, 0);
    return n > 0xff;
}

/* 0x1001e512, 0x1001e583: subclass the window for input kinds 3 and 1 */
U __cdecl input_hook_3(void)
{
    R(PlatWndProc, RT_WNDPROC) = plat_window_set_proc(R(PlatWindow, RT_HWND), saver_wndproc);
    if (!RU(RT_WNDPROC))
        return 0;
    plat_window_topmost(R(PlatWindow, RT_HWND));
    return 1;
}

U __cdecl input_hook_1(void)
{
    R(PlatWndProc, RT_WNDPROC) = plat_window_set_proc(R(PlatWindow, RT_HWND), wallpaper_wndproc);
    if (!RU(RT_WNDPROC))
        return 0;
    plat_window_double_clicks(R(PlatWindow, RT_HWND));
    wallpaper_single();
    return 1;
}

/* 0x1001e49a */
U __cdecl input_hook(void)
{
    switch (RU(RT_INPUT_KIND)) {
    case 1:
        return input_hook_1();
    case 3:
        return input_hook_3();
    case 2:
        return (U)input_hook_2() & 0xff;
    }
    return 1;
}

/* RtStartup (0x1001e2f5): RtInit, then the resource file (the game's own name with
 * ".rsf"-style extension from the original's string) */
U __cdecl RtStartup(HMODULE module, U arg, LPCSTR cmdline)
{
    char path[256];
    if (!RtInit((U)(uintptr_t)module, arg))
        return 0;
    plat_module_path(module, path, sizeof path);
    char *dot = crt_strrchr(path, '.');
    if (dot)
        str_copy(dot, (LPCSTR)ORIG_PTR(0x10075560));
    cmdline_parse((LPCSTR)(uintptr_t)(cmdline), (char *)(uintptr_t)(path));
    if (!colors_check() || !rt_measure_memory() || !input_hook() || !(U)scene_enter((char *)(uintptr_t)(path), (U)(0)))
        plat_msg_post(R(PlatWindow, RT_HWND), PLAT_WM_CLOSE, 0, 0);
    return (U)(uintptr_t)g_rt;
}
