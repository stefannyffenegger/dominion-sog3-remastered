/* The platform layer on SDL3: the window, messages and input (../platform.h). The engine
 * keeps Windows' language for events, so SDL's events become Windows' messages here, in a
 * queue of our own that behaves as Windows' does (as traced under Wine, tools/plattrace.py):
 *   PeekMessage takes posted messages first, then WM_QUIT, then input, then WM_PAINT while
 *     the window needs painting; a mouse message is preceded by WM_SETCURSOR, and moves
 *     waiting in the queue are merged;
 *   making the window sends what Windows sends a new visible window, in its order;
 *   TranslateMessage gives WM_CHAR by the keyboard layout; Alt makes keys WM_SYSKEY*;
 *   the default procedure closes on WM_CLOSE (WM_DESTROY follows), on Alt+F4 and on the
 *     window's close button, erases the background and answers as Windows does;
 *   gaining and losing the focus sends the activation messages.
 * Key codes are Windows' virtual keys and the scan codes of a PC keyboard. There is no
 * joystick (the reference runs have none either). */
#include "sdl_internal.h"
#include "strfmt.h"
#include <stdlib.h>
#include <string.h>

/* a key message's modifiers when it was made (lp bits 25-28: reserved in Windows) */
#define LP_SHIFT (1u << 25)
#define LP_CAPS (1u << 26)
#define LP_MODE (1u << 27)
#define LP_CTRL (1u << 28)

struct PlatWindow g_window;
PlatWndProc g_class_proc;
static PlatIcon g_class_icon;
static SDL_ThreadID g_main_thread;

/* ---- the queue ---- */

#define QUEUE_MAX 512
typedef struct {
    PlatMsg m[QUEUE_MAX];
    int head, count;
} Queue;
static Queue g_posted, g_input;
static SDL_Mutex *g_lock;
static int g_quit, g_quit_code;

static void lock(void)
{
    if (!g_lock)
        g_lock = SDL_CreateMutex();
    SDL_LockMutex(g_lock);
}
static void unlock(void) { SDL_UnlockMutex(g_lock); }

static PlatMsg *at(Queue *q, int i) { return &q->m[(q->head + i) % QUEUE_MAX]; }

static int push(Queue *q, const PlatMsg *m)
{
    if (q->count == QUEUE_MAX)
        return 0;
    *at(q, q->count++) = *m;
    return 1;
}

static void take(Queue *q, int i)
{
    for (int j = i; j > 0; j--)
        *at(q, j) = *at(q, j - 1);
    q->head = (q->head + 1) % QUEUE_MAX;
    q->count--;
}

static int matches(const PlatMsg *m, PlatWindow w, uint32_t first, uint32_t last)
{
    if (w && m->window != w)
        return 0;
    return (!first && !last) || (m->msg >= first && m->msg <= last);
}

/* ---- keys: SDL's scan codes to Windows' virtual keys and a PC keyboard's scan codes ---- */

typedef struct {
    uint8_t vk, scan, ext;
} Key;
static Key g_keys[SDL_SCANCODE_COUNT];

static void keys_init(void)
{
    static int done;
    if (done++)
        return;
    static const char letters_scan[26] = {0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                          0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c};
    for (int i = 0; i < 26; i++)
        g_keys[SDL_SCANCODE_A + i] = (Key){(uint8_t)('A' + i), (uint8_t)letters_scan[i], 0};
    for (int i = 0; i < 9; i++)
        g_keys[SDL_SCANCODE_1 + i] = (Key){(uint8_t)('1' + i), (uint8_t)(2 + i), 0};
    g_keys[SDL_SCANCODE_0] = (Key){'0', 0x0b, 0};
    for (int i = 0; i < 12; i++)
        g_keys[SDL_SCANCODE_F1 + i] = (Key){(uint8_t)(0x70 + i), (uint8_t)(i < 10 ? 0x3b + i : 0x57 + i - 10), 0};
    static const struct {
        SDL_Scancode sc;
        Key k;
    } t[] = {
        {SDL_SCANCODE_RETURN, {0x0d, 0x1c, 0}}, {SDL_SCANCODE_ESCAPE, {0x1b, 0x01, 0}}, {SDL_SCANCODE_BACKSPACE, {0x08, 0x0e, 0}},
        {SDL_SCANCODE_TAB, {0x09, 0x0f, 0}}, {SDL_SCANCODE_SPACE, {0x20, 0x39, 0}}, {SDL_SCANCODE_MINUS, {0xbd, 0x0c, 0}},
        {SDL_SCANCODE_EQUALS, {0xbb, 0x0d, 0}}, {SDL_SCANCODE_LEFTBRACKET, {0xdb, 0x1a, 0}},
        {SDL_SCANCODE_RIGHTBRACKET, {0xdd, 0x1b, 0}}, {SDL_SCANCODE_BACKSLASH, {0xdc, 0x2b, 0}},
        {SDL_SCANCODE_SEMICOLON, {0xba, 0x27, 0}}, {SDL_SCANCODE_APOSTROPHE, {0xde, 0x28, 0}},
        {SDL_SCANCODE_GRAVE, {0xc0, 0x29, 0}}, {SDL_SCANCODE_COMMA, {0xbc, 0x33, 0}}, {SDL_SCANCODE_PERIOD, {0xbe, 0x34, 0}},
        {SDL_SCANCODE_SLASH, {0xbf, 0x35, 0}}, {SDL_SCANCODE_CAPSLOCK, {0x14, 0x3a, 0}},
        {SDL_SCANCODE_PRINTSCREEN, {0x2c, 0x37, 1}}, {SDL_SCANCODE_SCROLLLOCK, {0x91, 0x46, 0}},
        {SDL_SCANCODE_PAUSE, {0x13, 0x45, 0}}, {SDL_SCANCODE_INSERT, {0x2d, 0x52, 1}}, {SDL_SCANCODE_HOME, {0x24, 0x47, 1}},
        {SDL_SCANCODE_PAGEUP, {0x21, 0x49, 1}}, {SDL_SCANCODE_DELETE, {0x2e, 0x53, 1}}, {SDL_SCANCODE_END, {0x23, 0x4f, 1}},
        {SDL_SCANCODE_PAGEDOWN, {0x22, 0x51, 1}}, {SDL_SCANCODE_RIGHT, {0x27, 0x4d, 1}}, {SDL_SCANCODE_LEFT, {0x25, 0x4b, 1}},
        {SDL_SCANCODE_DOWN, {0x28, 0x50, 1}}, {SDL_SCANCODE_UP, {0x26, 0x48, 1}}, {SDL_SCANCODE_NUMLOCKCLEAR, {0x90, 0x45, 1}},
        {SDL_SCANCODE_KP_DIVIDE, {0x6f, 0x35, 1}}, {SDL_SCANCODE_KP_MULTIPLY, {0x6a, 0x37, 0}},
        {SDL_SCANCODE_KP_MINUS, {0x6d, 0x4a, 0}}, {SDL_SCANCODE_KP_PLUS, {0x6b, 0x4e, 0}},
        {SDL_SCANCODE_KP_ENTER, {0x0d, 0x1c, 1}}, {SDL_SCANCODE_KP_1, {0x61, 0x4f, 0}}, {SDL_SCANCODE_KP_2, {0x62, 0x50, 0}},
        {SDL_SCANCODE_KP_3, {0x63, 0x51, 0}}, {SDL_SCANCODE_KP_4, {0x64, 0x4b, 0}}, {SDL_SCANCODE_KP_5, {0x65, 0x4c, 0}},
        {SDL_SCANCODE_KP_6, {0x66, 0x4d, 0}}, {SDL_SCANCODE_KP_7, {0x67, 0x47, 0}}, {SDL_SCANCODE_KP_8, {0x68, 0x48, 0}},
        {SDL_SCANCODE_KP_9, {0x69, 0x49, 0}}, {SDL_SCANCODE_KP_0, {0x60, 0x52, 0}}, {SDL_SCANCODE_KP_PERIOD, {0x6e, 0x53, 0}},
        {SDL_SCANCODE_NONUSBACKSLASH, {0xe2, 0x56, 0}}, {SDL_SCANCODE_APPLICATION, {0x5d, 0x5d, 1}},
        {SDL_SCANCODE_LCTRL, {0x11, 0x1d, 0}}, {SDL_SCANCODE_LSHIFT, {0x10, 0x2a, 0}}, {SDL_SCANCODE_LALT, {0x12, 0x38, 0}},
        {SDL_SCANCODE_LGUI, {0x5b, 0x5b, 1}}, {SDL_SCANCODE_RCTRL, {0x11, 0x1d, 1}}, {SDL_SCANCODE_RSHIFT, {0x10, 0x36, 0}},
        {SDL_SCANCODE_RALT, {0x12, 0x38, 1}}, {SDL_SCANCODE_RGUI, {0x5c, 0x5c, 1}},
    };
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++)
        g_keys[t[i].sc] = t[i].k;
}

/* the numeric keypad without Num Lock: the keys printed under the digits */
static uint8_t keypad_vk(SDL_Scancode sc, uint8_t vk)
{
    static const uint8_t nav[10] = {0x2d, 0x23, 0x28, 0x22, 0x25, 0x0c, 0x27, 0x24, 0x26, 0x21};
    if (SDL_GetModState() & SDL_KMOD_NUM)
        return vk;
    if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9)
        return nav[sc - SDL_SCANCODE_KP_1 + 1];
    if (sc == SDL_SCANCODE_KP_0)
        return nav[0];
    if (sc == SDL_SCANCODE_KP_PERIOD)
        return 0x2e;
    return vk;
}

/* the main keyboard's + and - by the layout, as Windows gives VK_OEM_PLUS and VK_OEM_MINUS
 * (the table has the US keys' places); a key there that is neither gets VK_OEM_8 */
static uint8_t layout_sign_vk(SDL_Scancode sc, uint8_t vk)
{
    if (sc >= SDL_SCANCODE_KP_DIVIDE && sc <= SDL_SCANCODE_KP_PERIOD)
        return vk;
    SDL_Keycode k = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
    if (k == SDLK_MINUS)
        return PLAT_VK_OEM_MINUS;
    if (k == SDLK_PLUS || k == SDLK_EQUALS)
        return PLAT_VK_OEM_PLUS;
    return vk == PLAT_VK_OEM_PLUS || vk == PLAT_VK_OEM_MINUS ? 0xdf : vk;
}

/* the state as the messages so far left it (GetKeyState): bit 7 down, bit 0 toggled */
static uint8_t g_key_state[256];

static void key_state_update(const PlatMsg *m)
{
    int down = m->msg == PLAT_WM_KEYDOWN || m->msg == PLAT_WM_SYSKEYDOWN;
    if (!down && m->msg != PLAT_WM_KEYUP && m->msg != PLAT_WM_SYSKEYUP)
        return;
    uint8_t vk = (uint8_t)m->wp;
    int ext = (m->lp >> 24) & 1, scan = (m->lp >> 16) & 0xff;
    uint8_t side = vk == 0x10 ? (scan == 0x36 ? 0xa1 : 0xa0) : vk == 0x11 ? (ext ? 0xa3 : 0xa2) : vk == 0x12 ? (ext ? 0xa5 : 0xa4) : 0;
    uint8_t list[2] = {vk, side};
    for (int i = 0; i < (side ? 2 : 1); i++) {
        uint8_t k = list[i];
        if (down && !(g_key_state[k] & 0x80))
            g_key_state[k] ^= 1;
        g_key_state[k] = (uint8_t)((g_key_state[k] & 1) | (down ? 0x80 : 0));
    }
    if (side) { /* the generic key is down while either side is */
        uint8_t a = vk == 0x10 ? 0xa0 : vk == 0x11 ? 0xa2 : 0xa4;
        int any = (g_key_state[a] | g_key_state[a + 1]) & 0x80;
        g_key_state[vk] = (uint8_t)((g_key_state[vk] & 1) | (any ? 0x80 : 0));
    }
}

int16_t plat_key_state(int vk)
{
    uint8_t s = g_key_state[vk & 0xff];
    return (int16_t)((s & 0x80 ? 0x8000 : 0) | (s & 1));
}

/* GetAsyncKeyState: the keys and buttons as they are now */
int16_t plat_key_now(int vk)
{
    keys_init();
    vk &= 0xff;
    if (vk >= 1 && vk <= 6 && vk != 3) {
        SDL_MouseButtonFlags b = SDL_GetMouseState(NULL, NULL);
        int down = vk == 1 ? b & SDL_BUTTON_LMASK : vk == 2 ? b & SDL_BUTTON_RMASK : vk == 4 ? b & SDL_BUTTON_MMASK : 0;
        return down ? (int16_t)0x8000 : 0;
    }
    int n = 0;
    const bool *state = SDL_GetKeyboardState(&n);
    for (int sc = 0; sc < n && sc < SDL_SCANCODE_COUNT; sc++) {
        if (!state[sc] || !g_keys[sc].vk)
            continue;
        uint8_t k = g_keys[sc].vk;
        uint8_t side = k == 0x10 ? (sc == SDL_SCANCODE_RSHIFT ? 0xa1 : 0xa0)
                     : k == 0x11 ? (sc == SDL_SCANCODE_RCTRL ? 0xa3 : 0xa2)
                     : k == 0x12 ? (sc == SDL_SCANCODE_RALT ? 0xa5 : 0xa4) : 0;
        if (keypad_vk((SDL_Scancode)sc, k) == vk || side == vk)
            return (int16_t)0x8000;
    }
    return 0;
}

/* ---- text: Windows-1252 and UTF-8 ---- */

static const uint16_t g_cp1252[32] = {0x20ac, 0, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160,
                                      0x2039, 0x0152, 0, 0x017d, 0, 0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013,
                                      0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0, 0x017e, 0x0178};

static int to_1252(uint32_t cp) /* -1 if it has no character there */
{
    if (cp < 0x80 || (cp >= 0xa0 && cp <= 0xff))
        return (int)cp;
    for (int i = 0; i < 32; i++)
        if (g_cp1252[i] && g_cp1252[i] == cp)
            return 0x80 + i;
    return -1;
}

static void utf8_from_1252(const char *s, char *out, size_t n)
{
    size_t at = 0;
    for (const uint8_t *p = (const uint8_t *)s; *p && at + 4 < n; p++) {
        uint32_t cp = *p >= 0x80 && *p < 0xa0 ? g_cp1252[*p - 0x80] : *p;
        if (!cp)
            cp = '?';
        if (cp < 0x80) {
            out[at++] = (char)cp;
        } else if (cp < 0x800) {
            out[at++] = (char)(0xc0 | cp >> 6);
            out[at++] = (char)(0x80 | (cp & 0x3f));
        } else {
            out[at++] = (char)(0xe0 | cp >> 12);
            out[at++] = (char)(0x80 | ((cp >> 6) & 0x3f));
            out[at++] = (char)(0x80 | (cp & 0x3f));
        }
    }
    out[at] = 0;
}

static uint32_t cp1252_from_utf8(const char *s, char *out, uint32_t n)
{
    uint32_t len = 0;
    const uint8_t *p = (const uint8_t *)s;
    while (*p && len + 1 < n) {
        uint32_t cp = *p++;
        if (cp >= 0xc0) {
            int more = cp >= 0xf0 ? 3 : cp >= 0xe0 ? 2 : 1;
            cp &= 0x3fu >> more;
            while (more-- && (*p & 0xc0) == 0x80)
                cp = cp << 6 | (*p++ & 0x3fu);
        }
        int c = to_1252(cp);
        out[len++] = (char)(c < 0 ? '?' : c);
    }
    if (n)
        out[len] = 0;
    return len;
}

/* ---- the window ---- */

#define SETTINGS "Remastered" /* our own settings: a section of the game's Dominion.ini */
#define SETTINGS_FILE "Dominion.ini"

/* Alt+Enter: full screen or a window, remembered */
static void toggle_fullscreen(void)
{
    int full = !(SDL_GetWindowFlags(g_window.sdl) & SDL_WINDOW_FULLSCREEN);
    SDL_SetWindowFullscreen(g_window.sdl, full);
    plat_ini_write(SETTINGS, "Fullscreen", full ? "1" : "0", SETTINGS_FILE);
}

/* our settings written into Dominion.ini with their defaults where they are missing, so
 * players find them there (the game reads the same defaults without them) */
static void settings_defaults(void)
{
    static const char *const keys[][2] = {
        {"Fullscreen", "1"}, {"WindowScale", "2"}, {"Scale", "fit"}, {"Resolution", "screen"}, {"Zoom", "auto"},
        {"MouseButtons", "modern"}, {"HDPack", "none"},
    };
    char v[64];
    for (size_t i = 0; i < SDL_arraysize(keys); i++)
        if (!plat_ini_string(SETTINGS, keys[i][0], "", v, sizeof v, SETTINGS_FILE))
            plat_ini_write(SETTINGS, keys[i][0], keys[i][1], SETTINGS_FILE);
}

static PlatPoint g_mouse; /* the last position seen, client pixels */
static PlatPoint client_point(float x, float y);

static intptr_t send(uint32_t msg, uintptr_t wp, intptr_t lp)
{
    return g_window.exists && g_window.proc ? g_window.proc(&g_window, msg, wp, lp) : 0;
}

int plat_window_class(PlatWndProc proc, PlatIcon icon)
{
    g_class_proc = proc;
    g_class_icon = icon;
    return 0xc037; /* (the atom Wine gave it) */
}

void sdl_video_init(void)
{
    if (SDL_WasInit(SDL_INIT_VIDEO))
        return;
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
}

PlatWindow plat_window_create(const char *title, int w, int h)
{
    struct PlatWindow *win = &g_window;
    keys_init();
    sdl_video_init();
    if (win->exists)
        return NULL;
    settings_defaults();
    char utf8[512];
    utf8_from_1252(title ? title : "", utf8, sizeof utf8);
    /* full screen, as the original, or a window ([Remastered] in Dominion.ini; Alt+Enter
     * switches); $DOMINION_WINDOWED=<scale> for a window of that scale */
    const char *windowed = SDL_getenv("DOMINION_WINDOWED");
    int scale = windowed && *windowed ? SDL_atoi(windowed) : 0;
    int full = scale > 0 ? 0 : (int)plat_ini_int(SETTINGS, "Fullscreen", 1, SETTINGS_FILE);
    if (scale <= 0)
        scale = (int)plat_ini_int(SETTINGS, "WindowScale", 2, SETTINGS_FILE);
    if (scale < 1 || scale > 8)
        scale = 2;
    if (full) /* (the screen's size; a window remembers its own) */
        scale = 1;
    int ww = scale * w, wh = scale * h;
    if (full) { /* (made at the screen's size: without a window manager it would keep its own) */
        const SDL_DisplayMode *m = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
        if (m && m->w > 0 && m->h > 0)
            ww = m->w, wh = m->h;
    }
    SDL_Rect usable;
    if (!full && SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable) && usable.w > 0 && usable.h > 0) {
        /* the larger video modes: a smaller scale, so that the window fits on the screen */
        while (scale > 1 && (scale * w > usable.w || scale * h > usable.h))
            scale--;
        ww = scale * w, wh = scale * h;
        if (ww > usable.w || wh > usable.h) { /* (still too large: smaller, the same shape) */
            if ((int64_t)usable.w * h < (int64_t)usable.h * w)
                ww = usable.w, wh = (int)((int64_t)usable.w * h / w);
            else
                wh = usable.h, ww = (int)((int64_t)usable.h * w / h);
        }
    }
    win->sdl = SDL_CreateWindow(utf8, ww, wh, (full ? SDL_WINDOW_FULLSCREEN : 0) | SDL_WINDOW_RESIZABLE);
    if (!full)
        SDL_SetWindowFullscreenMode(win->sdl, NULL); /* (Alt+Enter: the desktop's size) */
    if (!win->sdl)
        return NULL;
    win->ren = SDL_CreateRenderer(win->sdl, NULL);
    if (!win->ren) {
        SDL_DestroyWindow(win->sdl);
        win->sdl = NULL;
        return NULL;
    }
    SDL_SetRenderVSync(win->ren, sdl_no_vsync() ? 0 : 1);
    if (g_class_icon)
        SDL_SetWindowIcon(win->sdl, (SDL_Surface *)g_class_icon);
    g_main_thread = SDL_GetCurrentThreadID();
    str_copyn(win->title, title ? title : "", sizeof win->title);
    win->proc = g_class_proc;
    win->exists = win->visible = win->active = 1;
    win->minimized = 0;
    win->origin = (PlatPoint){0, 0};
    sdl_display_window_ready();
    { /* the pointer where it is (on a new X display: in the middle) */
        float gx, gy;
        int wx = 0, wy = 0;
        SDL_GetGlobalMouseState(&gx, &gy);
        SDL_GetWindowPosition(win->sdl, &wx, &wy);
        g_mouse = client_point(gx - (float)wx, gy - (float)wy);
    }

    /* what Windows sends a new visible window, in its order (the structures' contents are
     * not looked at by our procedures) */
    static uint8_t create_struct[48], calc_size[68], window_pos[28];
    if (!send(0x0081 /* WM_NCCREATE */, 0, (intptr_t)create_struct)) {
        plat_window_destroy(win);
        return NULL;
    }
    send(0x0083 /* WM_NCCALCSIZE */, 0, (intptr_t)calc_size);
    if (send(0x0001 /* WM_CREATE */, 0, (intptr_t)create_struct) == -1) {
        plat_window_destroy(win);
        return NULL;
    }
    send(PLAT_WM_SIZE, 0, (intptr_t)((uint32_t)h << 16 | (uint32_t)w));
    send(0x0003 /* WM_MOVE */, 0, 0);
    send(0x0018 /* WM_SHOWWINDOW */, 1, 0);
    send(0x0046 /* WM_WINDOWPOSCHANGING */, 0, (intptr_t)window_pos);
    send(PLAT_WM_QUERYNEWPALETTE, 0, 0);
    send(PLAT_WM_ACTIVATEAPP, 1, 0);
    send(PLAT_WM_NCACTIVATE, 1, 0);
    send(PLAT_WM_ACTIVATE, 1, 0);
    send(PLAT_WM_NCPAINT, 1, 0);
    send(0x0014 /* WM_ERASEBKGND */, 0, 0);
    send(PLAT_WM_WINDOWPOSCHANGED, 0, (intptr_t)window_pos);
    win->invalid = 1;
    return win;
}

void plat_window_destroy(PlatWindow w)
{
    if (!w || !w->exists)
        return;
    send(PLAT_WM_DESTROY, 0, 0);
    send(0x0082 /* WM_NCDESTROY */, 0, 0);
    w->exists = w->visible = 0;
    if (w->tex)
        SDL_DestroyTexture(w->tex);
    if (w->ren)
        SDL_DestroyRenderer(w->ren);
    if (w->sdl)
        SDL_DestroyWindow(w->sdl);
    w->tex = NULL, w->ren = NULL, w->sdl = NULL;
}

int plat_window_exists(PlatWindow w) { return w == &g_window && w->exists; }
int plat_window_visible(PlatWindow w) { return w == &g_window && w->exists && w->visible; }
int plat_window_minimized(PlatWindow w) { return w == &g_window && w->minimized; }

void plat_window_show(PlatWindow w, int how)
{
    if (!plat_window_exists(w))
        return;
    w->visible = how != PLAT_SHOW_HIDE;
    if (w->visible) {
        SDL_ShowWindow(w->sdl);
        if (w->minimized) {
            SDL_RestoreWindow(w->sdl);
            w->minimized = 0;
        }
    } else {
        SDL_HideWindow(w->sdl);
    }
}

/* the title itself (WM_SETTEXT's default) */
static void title_set(PlatWindow w, const char *title)
{
    char utf8[512];
    str_copyn(w->title, title ? title : "", sizeof w->title);
    utf8_from_1252(w->title, utf8, sizeof utf8);
    SDL_SetWindowTitle(w->sdl, utf8);
}

/* SetWindowText: through the window's procedure, as WM_SETTEXT */
void plat_window_set_title(PlatWindow w, const char *title)
{
    if (plat_window_exists(w))
        plat_msg_send(w, 0x000c /* WM_SETTEXT */, 0, (intptr_t)(title ? title : ""));
}

void plat_window_topmost(PlatWindow w) { (void)w; }
/* as Windows' CS_DBLCLKS: only a window that asks gets double clicks (the game does not:
 * a quick second press is a press) */
static int g_double_clicks;
void plat_window_double_clicks(PlatWindow w)
{
    (void)w;
    g_double_clicks = 1;
}

int plat_window_client_rect(PlatWindow w, PlatRect *r)
{
    if (!plat_window_exists(w))
        return 0;
    uint32_t sw, sh, d;
    sdl_screen_mode(&sw, &sh, &d);
    *r = (PlatRect){0, 0, (int32_t)sw, (int32_t)sh};
    return 1;
}

/* the window fills the screen at 0,0: client and screen points are the same */
void plat_window_to_screen(PlatWindow w, PlatPoint *p) { (void)w, (void)p; }
void plat_window_from_screen(PlatWindow w, PlatPoint *p) { (void)w, (void)p; }

PlatWindow plat_window_foreground(void) { return g_window.exists && g_window.active ? &g_window : NULL; }
PlatWindow plat_window_active(void) { return plat_window_foreground(); }

void plat_window_bring_front(PlatWindow w)
{
    if (!plat_window_exists(w))
        return;
    plat_window_show(w, PLAT_SHOW_NORMAL);
    SDL_RaiseWindow(w->sdl);
}

PlatWndProc plat_window_set_proc(PlatWindow w, PlatWndProc proc)
{
    if (!plat_window_exists(w))
        return NULL;
    PlatWndProc old = w->proc;
    w->proc = proc;
    return old;
}

intptr_t plat_window_call_proc(PlatWndProc proc, PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp)
{
    return proc ? proc(w, msg, wp, lp) : plat_window_default(w, msg, wp, lp);
}

/* ---- painting ---- */

void plat_window_invalidate(PlatWindow w)
{
    w->invalid = 1;
    w->erase = 1;
}

void plat_window_validate(PlatWindow w) { w->invalid = 0; }

void plat_window_update(PlatWindow w)
{
    if (plat_window_exists(w) && w->invalid)
        send(PLAT_WM_PAINT, 0, 0);
}

/* BeginPaint and EndPaint: the background erased if it is due, the window valid again */
void plat_window_painted(PlatWindow w)
{
    if (w->erase) {
        w->erase = 0;
        send(0x0014 /* WM_ERASEBKGND */, 0, 0);
    }
    w->invalid = 0;
}

void plat_window_redraw_frame(PlatWindow w)
{
    if (plat_window_exists(w))
        send(PLAT_WM_NCPAINT, 1, 0);
}

/* ---- the default procedure ---- */

intptr_t plat_window_default(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp)
{
    switch (msg) {
    case 0x0081: /* WM_NCCREATE */
    case PLAT_WM_NCACTIVATE:
        return 1;
    case PLAT_WM_CLOSE:
        plat_window_destroy(w);
        return 0;
    case PLAT_WM_SYSCOMMAND:
        if ((wp & 0xfff0) == PLAT_SC_CLOSE)
            plat_msg_send(w, PLAT_WM_CLOSE, 0, 0);
        return 0;
    case PLAT_WM_SYSKEYDOWN:
        if (wp == PLAT_VK_F4 && (lp & (1 << 29)))
            plat_msg_send(w, PLAT_WM_SYSCOMMAND, PLAT_SC_CLOSE, 0);
        return 0;
    case PLAT_WM_ACTIVATE:
        if (wp & 0xffff)
            plat_msg_send(w, 0x0007 /* WM_SETFOCUS */, 0, 0);
        return 0;
    case PLAT_WM_PAINT:
        plat_window_painted(w);
        return 0;
    case 0x0014: /* WM_ERASEBKGND: the class's black brush (not over DirectDraw's screen) */
        if (!sdl_display_exclusive()) {
            PlatRect r;
            if (plat_window_client_rect(w, &r))
                sdl_screen_fill(&r, 0);
        }
        return 1;
    case PLAT_WM_SETCURSOR: /* the class's arrow in the client area */
        if ((lp & 0xffff) == 1) {
            plat_cursor_set(plat_cursor_system(PLAT_CURSOR_ARROW));
            return 1;
        }
        return 0;
    case PLAT_WM_GETTEXT: {
        uint32_t n = (uint32_t)str_len(w->title);
        if (!wp)
            return 0;
        if (n > wp - 1)
            n = (uint32_t)wp - 1;
        memcpy((char *)lp, w->title, n);
        ((char *)lp)[n] = 0;
        return (intptr_t)n;
    }
    case 0x000c: /* WM_SETTEXT */
        title_set(w, (const char *)lp);
        return 1;
    default:
        return 0;
    }
}

/* ---- messages ---- */

int plat_msg_post(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp)
{
    PlatMsg m = {w, msg, wp, lp, plat_tick_count(), 0, 0};
    lock();
    int ok = push(&g_posted, &m);
    unlock();
    return ok;
}

intptr_t plat_msg_send(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp)
{
    return plat_window_exists(w) && w->proc ? w->proc(w, msg, wp, lp) : 0;
}

void plat_msg_quit(int code)
{
    lock();
    g_quit = 1;
    g_quit_code = code;
    unlock();
}

/* the mouse in client pixels, from window coordinates */
static PlatPoint client_point(float x, float y)
{
    float lx = x, ly = y;
    if (g_window.ren)
        SDL_RenderCoordinatesFromWindow(g_window.ren, x, y, &lx, &ly);
    uint32_t w, h, d;
    sdl_screen_mode(&w, &h, &d);
    PlatPoint p = {(int32_t)SDL_floorf(lx), (int32_t)SDL_floorf(ly)};
    if (p.x < 0) p.x = 0;
    if (p.y < 0) p.y = 0;
    if (p.x >= (int32_t)w) p.x = (int32_t)w - 1;
    if (p.y >= (int32_t)h) p.y = (int32_t)h - 1;
    return p;
}

static uint32_t mouse_keys(void)
{
    uint32_t k = 0;
    SDL_MouseButtonFlags b = SDL_GetMouseState(NULL, NULL);
    SDL_Keymod mod = SDL_GetModState();
    if (b & SDL_BUTTON_LMASK) k |= 1;
    if (b & SDL_BUTTON_RMASK) k |= 2;
    if (mod & SDL_KMOD_SHIFT) k |= PLAT_MK_SHIFT;
    if (mod & SDL_KMOD_CTRL) k |= PLAT_MK_CONTROL;
    if (b & SDL_BUTTON_MMASK) k |= 0x10;
    return k;
}

static void input(uint32_t msg, uintptr_t wp, intptr_t lp)
{
    PlatMsg m = {&g_window, msg, wp, lp, plat_tick_count(), g_mouse.x, g_mouse.y};
    lock();
    /* a move replaces the move waiting last in the queue, as Windows merges them */
    if (msg == PLAT_WM_MOUSEMOVE && g_input.count) {
        PlatMsg *last = at(&g_input, g_input.count - 1);
        if (last->msg == PLAT_WM_MOUSEMOVE && last->wp == wp) {
            *last = m;
            unlock();
            return;
        }
    }
    push(&g_input, &m);
    unlock();
}

static void activate(int on)
{
    if (g_window.active == on || !g_window.exists)
        return;
    g_window.active = on;
    if (on) {
        send(PLAT_WM_ACTIVATEAPP, 1, 0);
        send(PLAT_WM_NCACTIVATE, 1, 0);
        send(PLAT_WM_ACTIVATE, 1, 0);
    } else {
        send(PLAT_WM_NCACTIVATE, 0, 0);
        send(PLAT_WM_ACTIVATE, 0, 0);
        send(PLAT_WM_ACTIVATEAPP, 0, 0);
        send(0x0008 /* WM_KILLFOCUS */, 0, 0);
    }
}

static uint64_t g_click_time;
static PlatPoint g_click_at;
static uint32_t g_click_msg;

/* SDL's events since the last look, as messages */
static void pump(void)
{
    SDL_Event e;
    if (!g_window.exists || SDL_GetCurrentThreadID() != g_main_thread)
        return;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            send(PLAT_WM_SYSCOMMAND, PLAT_SC_CLOSE, 0);
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            if ((e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_KP_ENTER) &&
                (e.key.mod & SDL_KMOD_ALT) && !(e.key.mod & SDL_KMOD_CTRL)) {
                if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat)
                    toggle_fullscreen(); /* (ours: the game doesn't see it) */
                break;
            }
            Key k = g_keys[e.key.scancode];
            if (!k.vk)
                break;
            uint8_t vk = layout_sign_vk(e.key.scancode, keypad_vk(e.key.scancode, k.vk));
            int down = e.type == SDL_EVENT_KEY_DOWN;
            int alt = (e.key.mod & SDL_KMOD_ALT) != 0, ctrl = (e.key.mod & SDL_KMOD_CTRL) != 0;
            int sys = (alt && !ctrl) || vk == PLAT_VK_F10 || (vk == PLAT_VK_MENU && !ctrl);
            uint32_t lp = 1u | (uint32_t)k.scan << 16 | (uint32_t)k.ext << 24 | (alt ? 1u << 29 : 0);
            /* (ours, in bits Windows keeps free: the modifiers as they were, for the character;
             * by the time the message is handled they may be up) */
            lp |= (e.key.mod & SDL_KMOD_SHIFT ? LP_SHIFT : 0) | (e.key.mod & SDL_KMOD_CAPS ? LP_CAPS : 0) |
                  (e.key.mod & SDL_KMOD_MODE ? LP_MODE : 0) | (ctrl ? LP_CTRL : 0);
            if (!down)
                lp |= 1u << 30 | 1u << 31;
            else if (e.key.repeat)
                lp |= 1u << 30;
            input(down ? (sys ? PLAT_WM_SYSKEYDOWN : PLAT_WM_KEYDOWN) : (sys ? PLAT_WM_SYSKEYUP : PLAT_WM_KEYUP), vk,
                  (intptr_t)lp);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION:
            g_mouse = client_point(e.motion.x, e.motion.y);
            input(PLAT_WM_MOUSEMOVE, mouse_keys(), (intptr_t)((uint32_t)(uint16_t)g_mouse.y << 16 | (uint16_t)g_mouse.x));
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            g_mouse = client_point(e.button.x, e.button.y);
            int down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            uint32_t msg = e.button.button == SDL_BUTTON_LEFT ? (down ? PLAT_WM_LBUTTONDOWN : PLAT_WM_LBUTTONUP)
                         : e.button.button == SDL_BUTTON_RIGHT ? (down ? PLAT_WM_RBUTTONDOWN : PLAT_WM_RBUTTONUP)
                         : e.button.button == SDL_BUTTON_MIDDLE ? (down ? PLAT_WM_MBUTTONDOWN : 0x0208u) : 0;
            if (!msg)
                break;
            if (down && g_double_clicks) { /* a second press soon and near: a double click (500 ms, 4 pixels) */
                uint64_t now = SDL_GetTicks();
                if (msg == g_click_msg && now - g_click_time <= 500 && SDL_abs(g_mouse.x - g_click_at.x) <= 2 &&
                    SDL_abs(g_mouse.y - g_click_at.y) <= 2) {
                    msg += 2; /* WM_?BUTTONDBLCLK */
                    g_click_msg = 0;
                } else {
                    g_click_msg = msg;
                    g_click_time = now;
                    g_click_at = g_mouse;
                }
            }
            input(msg, mouse_keys(), (intptr_t)((uint32_t)(uint16_t)g_mouse.y << 16 | (uint16_t)g_mouse.x));
            break;
        }
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            activate(1);
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            activate(0);
            break;
        case SDL_EVENT_WINDOW_MINIMIZED:
            g_window.minimized = 1;
            send(PLAT_WM_SIZE, 1 /* SIZE_MINIMIZED */, 0);
            break;
        case SDL_EVENT_WINDOW_RESTORED: {
            g_window.minimized = 0;
            uint32_t w, h, d;
            sdl_screen_mode(&w, &h, &d);
            send(PLAT_WM_SIZE, 0, (intptr_t)(h << 16 | w));
            sdl_present(1);
            break;
        }
        case SDL_EVENT_WINDOW_EXPOSED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            sdl_present(1);
            break;
        default:
            break;
        }
    }
}

int plat_msg_peek(PlatMsg *m, PlatWindow w, uint32_t first, uint32_t last, uint32_t flags)
{
    int remove = flags & PLAT_PEEK_REMOVE;
    pump();
    sdl_present_if_due();
    lock();
    for (int i = 0; i < g_posted.count; i++)
        if (matches(at(&g_posted, i), w, first, last)) {
            *m = *at(&g_posted, i);
            if (remove)
                take(&g_posted, i);
            unlock();
            return 1;
        }
    if (g_quit && !w && ((!first && !last) || (PLAT_WM_QUIT >= first && PLAT_WM_QUIT <= last))) {
        *m = (PlatMsg){NULL, PLAT_WM_QUIT, (uintptr_t)g_quit_code, 0, plat_tick_count(), g_mouse.x, g_mouse.y};
        if (remove)
            g_quit = 0;
        unlock();
        return 1;
    }
    for (int i = 0; i < g_input.count; i++)
        if (matches(at(&g_input, i), w, first, last)) {
            *m = *at(&g_input, i);
            if (remove)
                take(&g_input, i);
            unlock();
            if (remove) {
                key_state_update(m);
                if (m->msg >= PLAT_WM_MOUSEMOVE && m->msg <= 0x0209) /* the cursor's shape first */
                    send(PLAT_WM_SETCURSOR, (uintptr_t)&g_window, (intptr_t)((uint32_t)m->msg << 16 | 1 /* HTCLIENT */));
            }
            return 1;
        }
    unlock();
    if (g_window.exists && g_window.invalid && (!w || w == &g_window) &&
        ((!first && !last) || (PLAT_WM_PAINT >= first && PLAT_WM_PAINT <= last))) {
        *m = (PlatMsg){&g_window, PLAT_WM_PAINT, 0, 0, plat_tick_count(), g_mouse.x, g_mouse.y};
        return 1;
    }
    return 0;
}

/* TranslateMessage: a key typed gives its character by the layout, then DispatchMessage */
intptr_t plat_msg_dispatch(const PlatMsg *m)
{
    if (m->msg == PLAT_WM_KEYDOWN || m->msg == PLAT_WM_SYSKEYDOWN) {
        uint8_t scan = (uint8_t)(m->lp >> 16);
        int ext = (m->lp >> 24) & 1;
        SDL_Scancode sc = SDL_SCANCODE_UNKNOWN;
        for (int i = 0; i < SDL_SCANCODE_COUNT; i++)
            if (g_keys[i].scan == scan && g_keys[i].ext == ext && g_keys[i].vk) {
                sc = (SDL_Scancode)i;
                break;
            }
        SDL_Keymod mod = (m->lp & LP_SHIFT ? SDL_KMOD_SHIFT : 0) | (m->lp & LP_CAPS ? SDL_KMOD_CAPS : 0) |
                         (m->lp & LP_MODE ? SDL_KMOD_MODE : 0) | (m->lp & LP_CTRL ? SDL_KMOD_CTRL : 0) |
                         (m->lp & (1 << 29) ? SDL_KMOD_ALT : 0);
        int c = -1;
        if (m->wp >= 0x60 && m->wp <= 0x69) /* the keypad's digits */
            c = '0' + (int)(m->wp - 0x60);
        else if (m->wp == 0x6a || m->wp == 0x6b || m->wp == 0x6d || m->wp == 0x6e || m->wp == 0x6f)
            c = "*+?-./"[m->wp - 0x6a];
        else if (sc != SDL_SCANCODE_UNKNOWN) {
            SDL_Keycode k = SDL_GetKeyFromScancode(sc, mod & (SDL_KMOD_SHIFT | SDL_KMOD_CAPS | SDL_KMOD_MODE), false);
            /* (false: the character with the modifiers; true would give the key's own) */
            if (!(k & SDLK_SCANCODE_MASK))
                c = to_1252(k);
        }
        if (c >= 0 && (mod & SDL_KMOD_CTRL) && !(mod & SDL_KMOD_ALT)) /* Ctrl+letter: its control code */
            c = (c | 0x20) >= 'a' && (c | 0x20) <= 'z' ? (c & 0x1f) : c == '[' ? 27 : c == ']' ? 29 : c == '\\' ? 28 : -1;
        if (c > 0 && c != 0x7f)
            plat_msg_post(m->window, m->msg == PLAT_WM_KEYDOWN ? PLAT_WM_CHAR : 0x0106 /* WM_SYSCHAR */, (uintptr_t)c, m->lp);
    }
    if (m->window && plat_window_exists(m->window) && m->window->proc)
        return m->window->proc(m->window, m->msg, m->wp, m->lp);
    return 0;
}

/* ---- the mouse ---- */

void plat_mouse_pos(PlatPoint *p) { *p = g_mouse; }

void plat_mouse_move_to(int32_t x, int32_t y)
{
    g_mouse = (PlatPoint){x, y};
    if (!g_window.exists || !g_window.ren)
        return;
    float wx = (float)x, wy = (float)y;
    SDL_RenderCoordinatesToWindow(g_window.ren, (float)x + 0.5f, (float)y + 0.5f, &wx, &wy);
    SDL_WarpMouseInWindow(g_window.sdl, wx, wy);
}

void plat_mouse_capture(PlatWindow w) { (void)w; SDL_CaptureMouse(true); }
void plat_mouse_release(void) { SDL_CaptureMouse(false); }

/* ---- cursors and the icon: Windows' resources made into SDL's ---- */

struct PlatCursor {
    SDL_Cursor *c;
};

static int g_cursor_count; /* ShowCursor's: shown while >= 0 */
static PlatCursor g_cursor;

static void cursor_apply(void)
{
    if (g_cursor && g_cursor->c && g_cursor_count >= 0) {
        SDL_SetCursor(g_cursor->c);
        SDL_ShowCursor();
    } else {
        SDL_HideCursor();
    }
}

PlatCursor plat_cursor_system(uint32_t id)
{
    static struct PlatCursor arrow, wait;
    sdl_video_init();
    PlatCursor c = id == PLAT_CURSOR_WAIT ? &wait : &arrow;
    if (!c->c)
        c->c = SDL_CreateSystemCursor(id == PLAT_CURSOR_WAIT ? SDL_SYSTEM_CURSOR_WAIT : SDL_SYSTEM_CURSOR_DEFAULT);
    return c;
}

/* a cursor's or icon's bitmap (a DIB with its AND mask below the colours) as an ARGB
 * surface, scaled by `scale` */
static SDL_Surface *dib_surface(const uint8_t *dib, uint32_t size, int scale)
{
    if (size < 40)
        return NULL;
    int32_t w = *(const int32_t *)(dib + 4), h2 = *(const int32_t *)(dib + 8);
    uint16_t bpp = *(const uint16_t *)(dib + 14);
    uint32_t used = *(const uint32_t *)(dib + 32), head = *(const uint32_t *)dib;
    int32_t h = h2 / 2;
    if (w <= 0 || h <= 0 || w > 256 || h > 256 || (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32))
        return NULL;
    uint32_t colors = bpp <= 8 ? (used ? used : 1u << bpp) : 0;
    const uint8_t *pal = dib + head;
    const uint8_t *xor_ = pal + colors * 4;
    uint32_t xor_pitch = (((uint32_t)w * bpp + 31) / 32) * 4, and_pitch = (((uint32_t)w + 31) / 32) * 4;
    const uint8_t *and_ = xor_ + xor_pitch * (uint32_t)h;
    if ((size_t)(and_ - dib) + and_pitch * (uint32_t)h > size)
        return NULL;
    SDL_Surface *s = SDL_CreateSurface(w * scale, h * scale, SDL_PIXELFORMAT_ARGB8888);
    if (!s)
        return NULL;
    for (int32_t y = 0; y < h; y++) {
        const uint8_t *xr = xor_ + (size_t)(h - 1 - y) * xor_pitch, *ar = and_ + (size_t)(h - 1 - y) * and_pitch;
        for (int32_t x = 0; x < w; x++) {
            int transparent = (ar[x / 8] >> (7 - x % 8)) & 1;
            uint32_t r, g, b, a = 0xff;
            if (bpp <= 8) {
                uint32_t i = bpp == 1 ? (xr[x / 8] >> (7 - x % 8)) & 1 : bpp == 4 ? (xr[x / 2] >> (x % 2 ? 0 : 4)) & 15 : xr[x];
                b = pal[i * 4], g = pal[i * 4 + 1], r = pal[i * 4 + 2];
            } else {
                const uint8_t *p = xr + (size_t)x * (bpp / 8);
                b = p[0], g = p[1], r = p[2];
                if (bpp == 32 && p[3])
                    a = p[3], transparent = 0;
            }
            if (transparent) /* (with colour too: an inverting pixel, shown black) */
                a = r | g | b ? 0xff : 0, r = g = b = 0;
            uint32_t px = a << 24 | r << 16 | g << 8 | b;
            for (int dy = 0; dy < scale; dy++)
                for (int dx = 0; dx < scale; dx++)
                    ((uint32_t *)((uint8_t *)s->pixels + (size_t)(y * scale + dy) * (size_t)s->pitch))[x * scale + dx] = px;
        }
    }
    return s;
}

/* the window's scale: its pixels per screen pixel, rounded */
static int window_scale(void)
{
    int pw = 0, ph = 0;
    uint32_t w, h, d;
    sdl_screen_mode(&w, &h, &d);
    if (!g_window.sdl || !SDL_GetWindowSizeInPixels(g_window.sdl, &pw, &ph) || !h)
        return 1;
    int sx = pw / (int)w, sy = ph / (int)h;
    int s = sx < sy ? sx : sy;
    return s < 1 ? 1 : s;
}

/* the group's entry closest to 32x32 (cursor groups: 14 bytes an entry, icon groups too) */
static uint32_t group_pick(const uint8_t *dir, int icon)
{
    uint16_t count = *(const uint16_t *)(dir + 4);
    uint32_t best = 0, best_score = 0xffffffffu;
    for (uint16_t i = 0; i < count; i++) {
        const uint8_t *e = dir + 6 + i * 14;
        uint32_t w = icon ? (e[0] ? e[0] : 256) : *(const uint16_t *)e;
        uint32_t bpp = *(const uint16_t *)(e + 6);
        uint32_t score = (w > 32 ? w - 32 : 32 - w) * 64 + (32 - (bpp > 32 ? 32 : bpp));
        if (score < best_score)
            best_score = score, best = *(const uint16_t *)(e + 12);
    }
    return best;
}

PlatCursor plat_image_cursor(const uint8_t *image, uint32_t id)
{
    const uint8_t *dir = plat_image_resource(image, 12, id, NULL);
    if (!dir)
        return NULL;
    uint32_t size = 0;
    const uint8_t *res = plat_image_resource(image, 1, group_pick(dir, 0), &size);
    if (!res || size < 4)
        return NULL;
    int scale = window_scale();
    SDL_Surface *s = dib_surface(res + 4, size - 4, scale);
    if (!s)
        return NULL;
    PlatCursor c = calloc(1, sizeof *c);
    if (c)
        c->c = SDL_CreateColorCursor(s, *(const uint16_t *)res * scale, *(const uint16_t *)(res + 2) * scale);
    SDL_DestroySurface(s);
    if (c && !c->c) {
        free(c);
        c = NULL;
    }
    return c;
}

PlatIcon plat_image_icon(const uint8_t *image, uint32_t id)
{
    const uint8_t *dir = plat_image_resource(image, 14, id, NULL);
    if (!dir)
        return NULL;
    uint32_t size = 0;
    const uint8_t *res = plat_image_resource(image, 3, group_pick(dir, 1), &size);
    return res ? (PlatIcon)dib_surface(res, size, 1) : NULL;
}

PlatCursor plat_cursor_set(PlatCursor c)
{
    PlatCursor old = g_cursor;
    g_cursor = c;
    cursor_apply();
    return old;
}

PlatCursor plat_cursor_get(void) { return g_cursor; }

int plat_cursor_show(int on)
{
    g_cursor_count += on ? 1 : -1;
    cursor_apply();
    return g_cursor_count;
}

void plat_cursor_destroy(PlatCursor c)
{
    if (!c || c == plat_cursor_system(PLAT_CURSOR_ARROW) || c == plat_cursor_system(PLAT_CURSOR_WAIT))
        return;
    if (g_cursor == c)
        plat_cursor_set(NULL);
    SDL_DestroyCursor(c->c);
    free(c);
}

/* ---- joysticks: none (JOYERR_UNPLUGGED, as the reference runs have it) ---- */

#define JOYERR_UNPLUGGED 167
int plat_joy_pos(int id, PlatJoyPos *p) { (void)id, (void)p; return JOYERR_UNPLUGGED; }
int plat_joy_capture(PlatWindow w, int id, uint32_t ms, int changed) { (void)w, (void)id, (void)ms, (void)changed; return JOYERR_UNPLUGGED; }
void plat_joy_release(int id) { (void)id; }
void plat_joy_calibrate(int id, uint32_t values[6]) { (void)id, (void)values; }

/* ---- the clipboard (UTF-8 on the system's side) ---- */

void plat_clipboard_set_text(PlatWindow w, const char *text)
{
    (void)w;
    size_t n = (size_t)str_len(text) * 3 + 1;
    char *utf8 = malloc(n);
    if (!utf8)
        return;
    utf8_from_1252(text, utf8, n);
    SDL_SetClipboardText(utf8);
    free(utf8);
}

uint32_t plat_clipboard_get_text(PlatWindow w, char *buf, uint32_t n)
{
    (void)w;
    char *t = SDL_GetClipboardText();
    uint32_t len = t ? cp1252_from_utf8(t, buf, n) : 0;
    SDL_free(t);
    if (!t && n)
        buf[0] = 0;
    return len;
}
