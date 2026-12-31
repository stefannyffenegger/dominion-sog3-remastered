/* The platform layer (docs/STEP3B_NATIVE.md, stage 2): everything our modules need from
 * the system goes through these functions. The first implementation (win32/) calls Windows
 * exactly as the modules did; a second one on SDL3 and POSIX follows in stage 3.
 *
 * Handles are pointers, 4 bytes in the 32-bit build, because some live in the original's
 * data (ISO's network events and thread). A PlatMutex is kept in place, in 24 bytes: the
 * size of a Windows CRITICAL_SECTION and of an i386 pthread_mutex_t. The original's data
 * holds five of them. */
#ifndef PLATFORM_H
#define PLATFORM_H

#include <stddef.h>
#include <stdint.h>

/* the modules' callbacks are stdcall, as the original's (on every system: the 32-bit build) */
#ifdef _WIN32
#define PLAT_CALL __stdcall
#else
#define PLAT_CALL __attribute__((stdcall))
#endif

#define PLAT_FOREVER 0xffffffffu

/* ---- time ---- */

uint32_t plat_time_ms(void);    /* milliseconds since some start, wrapping (timeGetTime) */
uint32_t plat_tick_count(void); /* the same, of the coarser system tick (GetTickCount) */
uint32_t plat_perf_low(void);   /* the low 32 bits of a fast counter, for seeds */
void plat_sleep(uint32_t ms);
int32_t plat_unix_time(void);   /* seconds since 1970 (UTC) */

/* the local date and time (laid out like Windows' SYSTEMTIME) */
typedef struct {
    uint16_t year, month, day_of_week, day, hour, minute, second, ms;
} PlatDateTime;
void plat_local_time(PlatDateTime *t);

uint32_t plat_process_id(void);

/* A one-shot timer that calls `fn` on a thread of its own after `ms`. 0 if none could be
 * started. */
uint32_t plat_timer_once(uint32_t ms, void (*fn)(void));
void plat_timer_cancel(uint32_t id);

/* ---- threads ---- */

typedef struct PlatThread *PlatThread;
typedef uint32_t(PLAT_CALL *PlatThreadFn)(void *arg);

PlatThread plat_thread_start(PlatThreadFn fn, void *arg); /* NULL on failure */
int plat_thread_wait(PlatThread t, uint32_t ms);          /* 1 once it has ended */
int plat_thread_exit_code(PlatThread t, uint32_t *code);  /* 1 once it has ended, with its code */
void plat_thread_exit(uint32_t code);                     /* ends the calling thread */
void plat_thread_kill(PlatThread t);
void plat_thread_close(PlatThread t);                     /* frees the handle; the thread runs on */

/* ---- locks ---- */

typedef struct {
    uint32_t opaque[6];
} PlatMutex;
void plat_mutex_init(PlatMutex *m);
void plat_mutex_lock(PlatMutex *m); /* recursive, like a critical section */
void plat_mutex_unlock(PlatMutex *m);
void plat_mutex_destroy(PlatMutex *m);

/* ---- events ---- */

typedef struct PlatEvent *PlatEvent;
PlatEvent plat_event_create(int manual_reset); /* starts unset */
void plat_event_set(PlatEvent e);
int plat_event_wait(PlatEvent e, uint32_t ms);                 /* 1 if set, 0 on time-out */
int plat_event_wait_any(int n, PlatEvent *e, uint32_t ms);     /* the index set, or -1 */
void plat_event_close(PlatEvent e);

/* ---- thread-local values and atomics ---- */

#define PLAT_TLS_NONE 0xffffffffu
uint32_t plat_tls_alloc(void);
void plat_tls_free(uint32_t slot);
void *plat_tls_get(uint32_t slot);
void plat_tls_set(uint32_t slot, void *value);

int32_t plat_atomic_xchg(volatile int32_t *p, int32_t v);
int32_t plat_atomic_cas(volatile int32_t *p, int32_t v, int32_t expected); /* returns the old value */

/* ---- files ----
 * Paths are the game's own: Windows paths with backslashes, relative to the game folder or
 * absolute. The Windows implementation passes them on; the POSIX one will map them onto real
 * paths, ignoring case as Windows does. */

typedef struct PlatFile *PlatFile; /* NULL: could not be opened */
#define PLAT_READ 1
#define PLAT_WRITE 2
#define PLAT_SHARE_READ 4  /* others may read it meanwhile */
#define PLAT_SHARE_WRITE 8 /* and write */
enum { PLAT_OPEN_EXISTING, PLAT_CREATE_ALWAYS, PLAT_CREATE_NEW, PLAT_OPEN_ALWAYS };
enum { PLAT_SEEK_SET, PLAT_SEEK_CUR, PLAT_SEEK_END };

/* a time stamp as Windows keeps them: 100 ns units since 1601 (FILETIME) */
typedef struct {
    uint32_t low, high;
} PlatFileTime;

PlatFile plat_file_open(const char *path, uint32_t access, int how);
int plat_file_read(PlatFile f, void *buf, uint32_t n, uint32_t *done);  /* 1 on success */
int plat_file_write(PlatFile f, const void *buf, uint32_t n, uint32_t *done);
uint32_t plat_file_seek(PlatFile f, int32_t offset, int whence); /* PLAT_SEEK_*; the new position or 0xffffffff */
uint32_t plat_file_size(PlatFile f);                             /* 0xffffffff on failure */
int plat_file_times(PlatFile f, PlatFileTime *created, PlatFileTime *accessed, PlatFileTime *written);
int plat_file_set_times(PlatFile f, const PlatFileTime *created, const PlatFileTime *accessed,
                        const PlatFileTime *written);
void plat_file_close(PlatFile f);
const void *plat_file_map(PlatFile f); /* the whole file, read-only; NULL on failure */
void plat_file_unmap(const void *view);

#define PLAT_ATTR_READONLY 0x01
#define PLAT_ATTR_DIRECTORY 0x10
#define PLAT_ATTR_NORMAL 0x80
#define PLAT_ATTR_NONE 0xffffffffu /* no such file */
uint32_t plat_file_attributes(const char *path);
int plat_file_set_attributes(const char *path, uint32_t attributes);
int plat_file_delete(const char *path);

/* finding files by a pattern with * and ? (in the last part of the path only) */
typedef struct PlatFind *PlatFind; /* NULL: nothing found */
typedef struct {
    uint32_t attributes;
    uint32_t size;
    char name[260];
} PlatFindData;
PlatFind plat_find_first(const char *pattern, PlatFindData *d);
int plat_find_next(PlatFind f, PlatFindData *d); /* 0 when there are no more */
void plat_find_close(PlatFind f);

uint32_t plat_current_dir(char *buf, uint32_t n); /* the length, 0 on failure */
uint32_t plat_windows_dir(char *buf, uint32_t n); /* where the game's dominion.ini lives */
uint32_t plat_getenv(const char *name, char *buf, uint32_t n); /* the length, 0 if unset */
#define PLAT_DRIVE_CDROM 5
uint32_t plat_drive_type(const char *root); /* GetDriveType's numbers */

/* ---- buffered files (Windows' mmio functions) ---- */

typedef struct PlatMmio *PlatMmio; /* NULL: could not be opened */
#define PLAT_MMIO_READ 0x0
#define PLAT_MMIO_WRITE 0x1
#define PLAT_MMIO_READWRITE 0x2
#define PLAT_MMIO_PARSE 0x100  /* only makes the path full, in place */
#define PLAT_MMIO_DELETE 0x200 /* only deletes; non-NULL on success */
#define PLAT_MMIO_CREATE 0x1000
#define PLAT_MMIO_EXIST 0x4000 /* only checks; non-NULL if it exists */
#define PLAT_MMIO_ALLOCBUF 0x10000

PlatMmio plat_mmio_open(char *path, uint32_t flags);
int32_t plat_mmio_read(PlatMmio f, void *buf, int32_t n);        /* bytes read, -1 on failure */
int32_t plat_mmio_write(PlatMmio f, const void *buf, int32_t n);
int32_t plat_mmio_seek(PlatMmio f, int32_t offset, int whence);  /* the new position, -1 on failure */
uint32_t plat_mmio_close(PlatMmio f);
uint32_t plat_mmio_rename(const char *from, const char *to);

/* ---- settings ---- */

/* .ini files (GetPrivateProfile*): a file without a folder is looked for in plat_windows_dir */
uint32_t plat_ini_int(const char *section, const char *key, int32_t def, const char *file);
uint32_t plat_ini_string(const char *section, const char *key, const char *def, char *buf, uint32_t n,
                         const char *file); /* the length */
int plat_ini_write(const char *section, const char *key, const char *value, const char *file);

/* the registry, which the scripts can use (roots as Windows' HKEY_* numbers) */
typedef struct PlatKey *PlatKey;
#define PLAT_HKEY_CURRENT_USER ((PlatKey)(uintptr_t)0x80000001u)
#define PLAT_HKEY_LOCAL_MACHINE ((PlatKey)(uintptr_t)0x80000002u)
#define PLAT_HKEY_CURRENT_CONFIG ((PlatKey)(uintptr_t)0x80000005u)
#define PLAT_REG_SZ 1
#define PLAT_REG_BINARY 3
int plat_reg_open(PlatKey root, const char *path, PlatKey *out); /* 0 on success */
int plat_reg_create(PlatKey root, const char *path, PlatKey *out);
int plat_reg_get(PlatKey k, const char *name, void *out, uint32_t *size);
int plat_reg_set(PlatKey k, const char *name, uint32_t type, const void *data, uint32_t size);
int plat_reg_delete_key(PlatKey k, const char *path);
int plat_reg_delete_value(PlatKey k, const char *name);
void plat_reg_close(PlatKey k);

/* ---- memory ---- */

#define PLAT_MEM_READ 1
#define PLAT_MEM_WRITE 2
#define PLAT_MEM_EXEC 4
void *plat_mem_alloc_at(void *addr, uint32_t size); /* zeroed, read-write; at addr (NULL: anywhere), NULL if not free */
void plat_mem_free(void *p);
int plat_mem_protect(void *p, uint32_t size, uint32_t prot);
int plat_mem_readable(const void *p, uint32_t size); /* all of it can be read (IsBadReadPtr) */

/* ---- the original files as data, and modules ----
 * The original DLLs are mapped as data, as Windows' LoadLibraryEx(DONT_RESOLVE_DLL_REFERENCES)
 * does: their sections at their preferred base if it is free, relocated otherwise, with the
 * sections' protections (code only readable); no imports, no entry point. A mapped image's
 * base stands for it, as a module handle does (peimage.c, the same on every system). */

uint8_t *plat_image_map(const char *path); /* NULL on failure */
/* resource `id` of numeric `type` (the first language), or NULL */
const void *plat_image_resource(const uint8_t *image, uint32_t type, uint32_t id, uint32_t *size);
/* string resource `id` as LoadStringA gives it (Windows-1252): the length, 0 if missing */
int plat_image_string(const uint8_t *image, uint32_t id, char *buf, int n);
/* section `name` (".text"): its address and size (NULL, 0 if none) */
uint8_t *plat_image_section(const uint8_t *image, const char *name, uint32_t *size);
/* calls fn for each 32-bit address the relocation table lists (its place in the image) */
void plat_image_relocations(const uint8_t *image, void (*fn)(uint8_t *site, void *ctx), void *ctx);
/* every section writable (to change the image), and back to the loader's protections */
void plat_image_unprotect(const uint8_t *image);
void plat_image_protect(const uint8_t *image);

/* the file a module (one of ours, a mapped image, or NULL for the program) was loaded from */
uint32_t plat_module_path(const void *module, char *buf, uint32_t n);
uint32_t plat_module_path_of(const void *addr, char *buf, uint32_t n); /* of the module holding addr */

/* modules the engine loads by name (its plugins); a name table in a native build */
typedef struct PlatModule *PlatModule;
PlatModule plat_module_load(const char *name);
void *plat_program_module(void); /* the program's own handle (GetModuleHandle(NULL)) */
void *plat_module_symbol(PlatModule m, const char *name);
void plat_module_free(PlatModule m);

/* the native build's modules: a name table each (generated by tools/mkmodule.py from the
 * module's .def file), which plat_module_load finds by the module's file name. Its DllMain
 * is called on the first load, after the modules it needs */
typedef struct {
    const char *name; /* as Windows exports it */
    void *addr;
    uint16_t ordinal;
} PlatExport;
typedef int(PLAT_CALL *PlatDllMain)(void *module, uint32_t reason, void *reserved);
typedef struct {
    const char *file; /* "ISO.R32" */
    const PlatExport *exports;
    uint32_t count;
    PlatDllMain entry;
    const char *const *deps; /* the modules loaded first, NULL-terminated */
} PlatModuleInfo;
extern const PlatModuleInfo *const plat_native_modules[]; /* the program's, NULL-terminated */

/* ---- the window, messages and input ----
 * The engine's language for events stays Windows': message numbers (PLAT_WM_*), key codes
 * (PLAT_VK_*) and how they pack their two parameters (a mouse position is y << 16 | x, in
 * client pixels; keys and buttons as below). The Windows implementation is Windows itself;
 * the SDL one turns its events into these messages, in a queue of its own. Window procedures
 * can be replaced and chained (the game logic and the engine's run modes do), and a message
 * the engine sends itself is one more message in that queue. */

typedef struct PlatWindow *PlatWindow;
typedef intptr_t(PLAT_CALL *PlatWndProc)(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp);

/* a message as PlatMsg (laid out like Windows' MSG) */
typedef struct {
    PlatWindow window;
    uint32_t msg;
    uintptr_t wp;
    intptr_t lp;
    uint32_t time;
    int32_t x, y;
} PlatMsg;

typedef struct {
    int32_t x, y;
} PlatPoint; /* like POINT */
typedef struct {
    int32_t left, top, right, bottom;
} PlatRect; /* like RECT */

#define PLAT_WM_DESTROY 0x0002
#define PLAT_WM_SIZE 0x0005
#define PLAT_WM_ACTIVATE 0x0006
#define PLAT_WM_PAINT 0x000f
#define PLAT_WM_CLOSE 0x0010
#define PLAT_WM_QUIT 0x0012
#define PLAT_WM_GETTEXT 0x000d
#define PLAT_WM_WININICHANGE 0x001a
#define PLAT_WM_ACTIVATEAPP 0x001c
#define PLAT_WM_SETCURSOR 0x0020
#define PLAT_WM_WINDOWPOSCHANGED 0x0047
#define PLAT_WM_NCPAINT 0x0085
#define PLAT_WM_NCACTIVATE 0x0086
#define PLAT_WM_KEYDOWN 0x0100
#define PLAT_WM_KEYUP 0x0101
#define PLAT_WM_CHAR 0x0102
#define PLAT_WM_SYSKEYDOWN 0x0104
#define PLAT_WM_SYSKEYUP 0x0105
#define PLAT_WM_SYSCOMMAND 0x0112
#define PLAT_WM_MOUSEMOVE 0x0200
#define PLAT_WM_LBUTTONDOWN 0x0201
#define PLAT_WM_LBUTTONUP 0x0202
#define PLAT_WM_LBUTTONDBLCLK 0x0203
#define PLAT_WM_RBUTTONDOWN 0x0204
#define PLAT_WM_RBUTTONUP 0x0205
#define PLAT_WM_MBUTTONDOWN 0x0207
#define PLAT_WM_QUERYNEWPALETTE 0x030f
#define PLAT_WM_PALETTECHANGED 0x0311
#define PLAT_WM_JOY1MOVE 0x03a0
#define PLAT_WM_JOY2MOVE 0x03a1
#define PLAT_WM_JOY1BUTTONDOWN 0x03b5
#define PLAT_WM_JOY2BUTTONDOWN 0x03b6
#define PLAT_WM_JOY1BUTTONUP 0x03b7
#define PLAT_WM_JOY2BUTTONUP 0x03b8
#define PLAT_WM_USER 0x0400

#define PLAT_SIZE_MAXIMIZED 2 /* PLAT_WM_SIZE */
#define PLAT_SC_CLOSE 0xf060  /* PLAT_WM_SYSCOMMAND */
#define PLAT_SC_PREVWINDOW 0xf050
#define PLAT_SC_RESTORE 0xf120
#define PLAT_SC_TASKLIST 0xf130
#define PLAT_SC_SCREENSAVE 0xf140
#define PLAT_MK_SHIFT 0x04 /* mouse messages' wp: keys and buttons held */
#define PLAT_MK_CONTROL 0x08

#define PLAT_VK_TAB 0x09
#define PLAT_VK_SHIFT 0x10
#define PLAT_VK_CONTROL 0x11
#define PLAT_VK_MENU 0x12 /* Alt */
#define PLAT_VK_PAUSE 0x13
#define PLAT_VK_ESCAPE 0x1b
#define PLAT_VK_PRIOR 0x21
#define PLAT_VK_NEXT 0x22
#define PLAT_VK_END 0x23
#define PLAT_VK_HOME 0x24
#define PLAT_VK_LEFT 0x25
#define PLAT_VK_UP 0x26
#define PLAT_VK_RIGHT 0x27
#define PLAT_VK_DOWN 0x28
#define PLAT_VK_SNAPSHOT 0x2c
#define PLAT_VK_DELETE 0x2e
#define PLAT_VK_ADD 0x6b      /* the keypad's + */
#define PLAT_VK_SUBTRACT 0x6d /* and - */
#define PLAT_VK_F4 0x73
#define PLAT_VK_OEM_PLUS 0xbb  /* the main keyboard's + (= on US keyboards) */
#define PLAT_VK_OEM_MINUS 0xbd /* and - */
#define PLAT_VK_F10 0x79

/* the engine's window: one class (its procedure and icon), then the full-screen window */
typedef struct PlatIcon *PlatIcon;
int plat_window_class(PlatWndProc proc, PlatIcon icon);      /* 0 on failure */
PlatWindow plat_window_create(const char *title, int w, int h); /* at 0,0, visible, no frame */
void plat_window_destroy(PlatWindow w);
int plat_window_exists(PlatWindow w);
int plat_window_visible(PlatWindow w);
int plat_window_minimized(PlatWindow w);
#define PLAT_SHOW_HIDE 0
#define PLAT_SHOW_NORMAL 1
#define PLAT_SHOW_MAXIMIZED 3
#define PLAT_SHOW 5
void plat_window_show(PlatWindow w, int how);
void plat_window_set_title(PlatWindow w, const char *title);
void plat_window_topmost(PlatWindow w);      /* above all others */
void plat_window_double_clicks(PlatWindow w); /* PLAT_WM_LBUTTONDBLCLK from now on */
int plat_window_client_rect(PlatWindow w, PlatRect *r); /* 0 on failure */
void plat_window_to_screen(PlatWindow w, PlatPoint *p);
void plat_window_from_screen(PlatWindow w, PlatPoint *p);
PlatWindow plat_window_foreground(void); /* the one that has the user's input (any program's) */
PlatWindow plat_window_active(void);     /* this program's active window */
void plat_window_bring_front(PlatWindow w); /* shown, active, in front and with the focus */

/* the procedure: replaced (the old one returned), called on, or the system's default */
PlatWndProc plat_window_set_proc(PlatWindow w, PlatWndProc proc);
intptr_t plat_window_call_proc(PlatWndProc proc, PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp);
intptr_t plat_window_default(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp);

/* messages: posted (queued), sent (the procedure called now), looked for in the queue */
int plat_msg_post(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp);
intptr_t plat_msg_send(PlatWindow w, uint32_t msg, uintptr_t wp, intptr_t lp);
#define PLAT_PEEK_REMOVE 1
#define PLAT_PEEK_NOYIELD 2
/* the first message for w (NULL: any) from `first` to `last` (0, 0: any); 1 if there is one */
int plat_msg_peek(PlatMsg *m, PlatWindow w, uint32_t first, uint32_t last, uint32_t flags);
void plat_msg_quit(int code); /* PLAT_WM_QUIT comes next */
/* a message taken from the queue to its window's procedure, keys giving PLAT_WM_CHAR too
 * (TranslateMessage, DispatchMessage): the program's message loop */
intptr_t plat_msg_dispatch(const PlatMsg *m);

/* the keyboard: bit 15 while a key is down. plat_key_state as the messages so far have
 * left it; plat_key_now at this moment */
int16_t plat_key_state(int vk);
int16_t plat_key_now(int vk);

/* the mouse, in screen pixels */
void plat_mouse_pos(PlatPoint *p);
void plat_mouse_move_to(int32_t x, int32_t y);
void plat_mouse_capture(PlatWindow w); /* its messages come to w even outside it */
void plat_mouse_release(void);

/* cursors: the system's, or the original's (cursor resources of a mapped image) */
typedef struct PlatCursor *PlatCursor;
#define PLAT_CURSOR_ARROW 32512
#define PLAT_CURSOR_WAIT 32514
PlatCursor plat_cursor_system(uint32_t id);
PlatCursor plat_image_cursor(const uint8_t *image, uint32_t id); /* the group's entry for the system size */
PlatIcon plat_image_icon(const uint8_t *image, uint32_t id);
PlatCursor plat_cursor_set(PlatCursor c); /* the old one; NULL hides it */
PlatCursor plat_cursor_get(void);
int plat_cursor_show(int on);             /* a count, as ShowCursor: shown while >= 0 */
void plat_cursor_destroy(PlatCursor c);

/* joysticks 0 and 1: positions (laid out like JOYINFO) and capture, which sends
 * PLAT_WM_JOY* to w every `ms` (only on changes if `changed`); 0 on success */
typedef struct {
    uint32_t x, y, z, buttons;
} PlatJoyPos;
int plat_joy_pos(int id, PlatJoyPos *p);
int plat_joy_capture(PlatWindow w, int id, uint32_t ms, int changed);
void plat_joy_release(int id);
void plat_joy_calibrate(int id, uint32_t values[6]); /* SYSTEM.INI's joycalN, for the driver */

/* the clipboard's text */
void plat_clipboard_set_text(PlatWindow w, const char *text);
uint32_t plat_clipboard_get_text(PlatWindow w, char *buf, uint32_t n); /* the length; 0 if none */

/* ---- display (subsystem 6) ----
 * DirectDraw's model, which the engine and Smacker are written for: a display that takes
 * the screen exclusively in a mode, a flip chain of surfaces (front, back, maybe a third),
 * offscreen surfaces, locking a surface for its pixels, colour fills and copies between
 * surfaces, and palettes attached to the front surface. Results are DirectDraw's codes.
 * On Windows each call is the DirectDraw call it replaces; the SDL implementation keeps
 * the surfaces in memory and shows the front one. */
typedef struct PlatDisplay *PlatDisplay; /* NULL: none */
typedef struct PlatSurface *PlatSurface;
typedef struct PlatPalette *PlatPalette;
typedef int32_t PlatDdResult;
#define PLAT_DD_OK 0
#define PLAT_DD_LOST ((PlatDdResult)0x887601c2)          /* the surface lost its memory */
#define PLAT_DD_BUSY ((PlatDdResult)0x887601ae)
#define PLAT_DD_DRAWING ((PlatDdResult)0x8876021c)       /* still flipping or copying */
#define PLAT_DD_NO_EXCLUSIVE ((PlatDdResult)0x887600e1)
#define PLAT_DD_EXCLUSIVE_SET ((PlatDdResult)0x88760245)
/* cooperation with the desktop (DirectDraw's DDSCL_*) */
#define PLAT_DD_FULLSCREEN 0x1
#define PLAT_DD_ALLOWREBOOT 0x2
#define PLAT_DD_NORMAL 0x8
#define PLAT_DD_EXCLUSIVE 0x10
#define PLAT_DD_ALLOWMODEX 0x40
/* where an offscreen surface lives (DDSCAPS_*) */
#define PLAT_SURF_OFFSCREEN 0x40
#define PLAT_SURF_SYSTEM 0x800
#define PLAT_SURF_VIDEO 0x4000
typedef struct {
    uint8_t r, g, b, flags; /* laid out like PALETTEENTRY */
} PlatColor;
#define PLAT_COLOR_RESERVED 0x1   /* may be animated (PC_RESERVED) */
#define PLAT_COLOR_NOCOLLAPSE 0x4 /* (PC_NOCOLLAPSE) */
typedef struct {
    uint8_t *bits;
    int32_t pitch;              /* bytes per row */
    uint32_t w, h;
    uint32_t depth;             /* bits per pixel */
    uint32_t rmask, gmask, bmask; /* the colour masks when depth > 8 */
} PlatLock;
typedef void(PLAT_CALL *PlatModeFn)(void *ctx, uint32_t w, uint32_t h, uint32_t depth);

PlatDisplay plat_display_open(void);
void plat_display_close(PlatDisplay d);
PlatDdResult plat_display_cooperate(PlatDisplay d, PlatWindow w, uint32_t flags);
PlatDdResult plat_display_modes(PlatDisplay d, PlatModeFn fn, void *ctx); /* each mode the screen has */
PlatDdResult plat_display_set_mode(PlatDisplay d, uint32_t w, uint32_t h, uint32_t depth);
PlatDdResult plat_display_restore_mode(PlatDisplay d);
uint32_t plat_display_video_memory(PlatDisplay d); /* the total, from the capabilities */
PlatDdResult plat_display_free_video_memory(PlatDisplay d, uint32_t *total, uint32_t *free);
void plat_display_show_desktop(PlatDisplay d); /* the desktop's surface to the front */

/* the screen's surface; with `back` buffers (1 or 2) a flip chain. pitch may be NULL */
PlatDdResult plat_surface_primary(PlatDisplay d, uint32_t back, PlatSurface *out, int32_t *pitch);
PlatSurface plat_surface_back(PlatSurface front);     /* the back buffer; NULL on failure */
PlatSurface plat_surface_attached(PlatSurface front); /* the first surface attached to it */
PlatDdResult plat_surface_create(PlatDisplay d, uint32_t w, uint32_t h, uint32_t where, PlatSurface *out);
uint32_t plat_surface_release(PlatSurface s); /* the references left */
PlatDdResult plat_surface_lock(PlatSurface s, PlatLock *l); /* waits while it is busy */
PlatDdResult plat_surface_unlock(PlatSurface s);
PlatDdResult plat_surface_fill(PlatSurface s, const PlatRect *r, uint32_t color); /* r NULL: all */
PlatDdResult plat_surface_copy(PlatSurface dst, uint32_t x, uint32_t y, PlatSurface src, const PlatRect *r,
                               int wait);
PlatDdResult plat_surface_flip(PlatSurface front, int wait);
PlatDdResult plat_surface_can_flip(PlatSurface s);
PlatDdResult plat_surface_copied(PlatSurface s); /* PLAT_DD_OK once its copies are done */
PlatDdResult plat_surface_lost(PlatSurface s);
PlatDdResult plat_surface_restore(PlatSurface s);
PlatDdResult plat_surface_set_palette(PlatSurface s, PlatPalette p);

PlatDdResult plat_palette_create(PlatDisplay d, int all256, const PlatColor *colors, PlatPalette *out);
PlatDdResult plat_palette_set(PlatPalette p, uint32_t first, uint32_t n, const PlatColor *colors);
void plat_palette_release(PlatPalette p);

/* the desktop's screen: its size, what it can show (GetDeviceCaps' indices), and the system
 * palette (the 20 colours Windows keeps, and the rest as realized) */
#define PLAT_CAPS_WIDTH 8
#define PLAT_CAPS_HEIGHT 10
#define PLAT_CAPS_DEPTH 12
#define PLAT_CAPS_PLANES 14
#define PLAT_CAPS_PALETTE_SIZE 104
#define PLAT_CAPS_COLORS 24 /* reserved colours of a palette screen; -1 above 8 bits */
int32_t plat_screen_width(void);
int32_t plat_screen_height(void);
/* ours: the size of the battle in free-size mode ([Remastered] Resolution=WxH or screen);
 * 0 in the original's mode (Resolution=classic: VideoMode's size) */
int plat_game_size(uint32_t *w, uint32_t *h);
/* ours: in a free-size battle, the original video mode whose interface art it shows (the
 * game logic sets it, the sprite engine lays the screen out by it); 0, 0: none */
void plat_set_layout(uint32_t art_w, uint32_t art_h);
int plat_layout(uint32_t *art_w, uint32_t *art_h);
void plat_set_art_only(int on); /* free sizes: only the art's rectangle (bottom centre) shows */
int32_t plat_screen_caps(int what);
void plat_system_palette(uint32_t first, uint32_t n, PlatColor *out);
void plat_system_palette_static(int keep); /* SetSystemPaletteUse */
void plat_default_palette(uint32_t first, uint32_t n, PlatColor *out);

/* the window's drawing origin (mouse positions are turned into the engine's coordinates
 * with it), and redrawing */
void plat_window_set_origin(PlatWindow w, int32_t x, int32_t y);
void plat_window_get_origin(PlatWindow w, PlatPoint *p);
void plat_window_to_logical(PlatWindow w, PlatPoint *p); /* a client point less the origin */

/* (ours) an overlay over the screen (the map editor's panel; SDL layer only, a no-op
 * elsewhere): `fn` draws into the picture about to be shown (0x00rrggbb, w x h, the
 * screen's coordinates), with the 8-bit screen's palette (as 0x00rrggbb; NULL when the
 * screen has none), and may queue text (8x8 pixels a character) drawn above it. A point
 * (x, y) of the engine's coordinates is (x + ox, y + oy) on it (the window's origin). NULL
 * ends the overlay. plat_overlay_dirty: show it again without waiting for the game. */
typedef void (*PlatOverlayFn)(uint32_t *frame, uint32_t w, uint32_t h, int32_t ox, int32_t oy, const uint32_t *palette);
void plat_overlay_set(PlatOverlayFn fn);
void plat_overlay_text(int x, int y, uint32_t rgb, const char *text);
void plat_overlay_dirty(void);

/* (ours) the HD renderer's twins (SDL layer, sdl/plat_hd.c; no-ops elsewhere): on with
 * an HD pack (HDPack in Dominion.ini). plat_hd_register gives an 8-bit picture (rows `pitch` bytes apart) a
 * twin at 2x (NULL: none); plat_hd_written: w x h pixels from p (rows `pitch` apart,
 * negative bottom up) were drawn, and their twin takes them doubled. */
int plat_hd_on(void);
uint8_t *plat_hd_register(const void *bits, int32_t pitch, uint32_t w, uint32_t h);
void plat_hd_unregister(const void *bits);
uint8_t *plat_hd_twin(const void *bits);
void plat_hd_written(const void *p, int32_t pitch, uint32_t w, uint32_t h);
void plat_hd_sync(const void *p, int32_t pitch, uint32_t w, uint32_t h); /* before a replay: takes what else drew */
/* Packs (milestone 3): a sprite replayed into a twin, described for the true-colour layer.
 * x, y, w, h: the area drawn, in the picture's rows as stored (1x); its first pixel shows
 * the source's pixel (sx0, sy0), and the source steps by dsx a pixel to the right and dsy a
 * row on. src: the source's pixels, kind << 8 | index (kind 0 none, 1 shadow, 3 drawn), its
 * rows top down. rgba: its replacement at 2x (0xaarrggbb), followed by it at 1x, or NULL. Called before the
 * replay (phase 0) and after it (1). */
/* An effect merge (SpriteSetBlitFX): the sprite mixed half and half with what is under it;
 * a sprite made brighter; what is under a sprite made brighter, evenly or as `light` has it;
 * its shadow alone */
enum { PLAT_HD_PLAIN, PLAT_HD_MIX, PLAT_HD_GAIN, PLAT_HD_GAIN_UNDER, PLAT_HD_LIGHT, PLAT_HD_SHADOW_ONLY };
typedef struct PlatHdSprite {
    int32_t x, y;
    uint32_t w, h;
    const uint16_t *src;
    uint32_t src_w, src_h;
    int32_t sx0, sy0, dsx, dsy;
    const uint32_t *cmap; /* the merge's colour map (team colours), or NULL */
    const uint32_t *rgba;
    const uint8_t *shade;   /* plat_hd_shade's, or NULL */
    const uint32_t *shadow; /* the shadow table of 256 entries; NULL: dithered with black */
    int effect;             /* PLAT_HD_* */
    uint32_t gain;          /* PLAT_HD_GAIN, _GAIN_UNDER: 256 is as it was */
    const uint8_t *light;   /* PLAT_HD_LIGHT: plat_hd_light's */
    int plain;              /* a plain bitmap's merge: never replayed, the twin takes the picture's indices */
    int copy;               /* src is the area's alone (w x h) and changes after the call */
} PlatHdSprite;
void plat_hd_flush(void);   /* queued work done: before freeing a sprite's or tile's src or pix */
int plat_hd_has_twin(const void *bits);
uint32_t plat_hd_scale(void); /* the twins' scale now: 2, or 1 (a merge isn't replayed then, nor an effect one with packs: plat_hd_sprite does it) */
/* px: a picture of 2w x 2h, with room after it for its copy of w x h, made here */
void plat_hd_halve(uint32_t *px, uint32_t w, uint32_t h);
int plat_hd_packs_on(void); /* an HD pack is used, or $DOMINION_HD_EXPORT set */
void plat_hd_sprite(const void *bits, const PlatHdSprite *s, int phase);
void plat_hd_export(uint64_t key, uint32_t w, uint32_t h, const uint16_t *src); /* to $DOMINION_HD_EXPORT */
const uint32_t *plat_hd_pack(uint64_t key, uint32_t w, uint32_t h);              /* its 2x replacement (then at 1x), or NULL */
/* the sprite's shadow at 2x (then at 1x), its steps smoothed: 0 none - 255 full; NULL: it has none */
const uint8_t *plat_hd_shade(uint32_t w, uint32_t h, const uint16_t *src);
void plat_hd_free(const void *p); /* what plat_hd_shade gave, once no queued work uses it */
/* s's replacement in the colours of its map (s->cmap; only src, rgba and cmap are used); valid until the next call */
const uint32_t *plat_hd_team(const PlatHdSprite *s);
/* the palette (0x00rrggbb), as it is without a fade; *gen counts its changes */
const uint32_t *plat_hd_palette(uint32_t *gen);
/* a light sprite's brightening at 2x (then at 1x), its steps smoothed, in 256ths (0: none);
 * gains: that of its indices 2 to 6, 256 as it was. NULL: no memory */
const uint8_t *plat_hd_light(uint32_t w, uint32_t h, const uint16_t *src, const uint32_t *gains);
/* the palette about to be set is `full` (256 colours) faded to step / steps */
void plat_hd_fade(const PlatColor *full, uint32_t step, uint32_t steps);
/* A terrain tile drawn by its blitter (packs). The box bx, by, bw x bh (rows as stored) held
 * `old` (bw a row) before; the tile's top left is at ox, oy and the blitter was asked for
 * x0, y0 - x1, y1 (end excluded). src: the tile, 64 x 32, kind << 8 | index (3 in the
 * diamond); rgba: its replacement, 128 x 64 (then 64 x 32), as the colour layer has it (0xff000000 | rgb,
 * or 0 where transparent), or NULL. The blitters also write past their clip and past a
 * row's end: every pixel that changed is taken, and so is each pixel of the diamond within
 * x0, y0 - x1, y1 that shows the tile. */
typedef struct PlatHdTile {
    int32_t bx, by;
    uint32_t bw, bh;
    const uint8_t *old;
    int32_t ox, oy, x0, y0, x1, y1;
    const uint16_t *src;
    const uint8_t *pix; /* src's indices, 64 a row, or NULL */
    const uint32_t *rgba;
} PlatHdTile;
void plat_hd_tile(const void *bits, const PlatHdTile *s);
void plat_window_invalidate(PlatWindow w);               /* all of it, background erased */
void plat_window_validate(PlatWindow w);
void plat_window_update(PlatWindow w);  /* a pending paint now */
void plat_window_painted(PlatWindow w); /* answers a paint message */
void plat_window_redraw_frame(PlatWindow w);
/* fills r (in the window's coordinates, after the origin) with a COLORREF: 0x00bbggrr, or
 * 0x0100iiii for palette entry i */
void plat_window_fill(PlatWindow w, const PlatRect *r, uint32_t color);
void plat_window_scroll(PlatWindow w, int32_t dx, int32_t dy, const PlatRect *r); /* within r */

/* the window's own palette (a GDI palette, realized on it): the engine keeps one in every
 * mode, and its fading and colour changes depend on it. The SDL implementation shows the
 * DirectDraw-style palette instead and only keeps these as objects */
typedef struct PlatWinPalette *PlatWinPalette;
PlatWinPalette plat_win_palette_create(const void *log); /* a LOGPALETTE: 0x300, count, colours */
void plat_win_palette_delete(PlatWinPalette p);
void plat_win_palette_animate(PlatWinPalette p, uint32_t first, uint32_t n, const PlatColor *colors);
/* selects p (NULL: the default palette) into the window and realizes it: the colours that
 * changed in the system palette, or (uint32_t)-1 if it could not be selected */
uint32_t plat_window_realize(PlatWindow w, PlatWinPalette p, int background);

/* ---- sound (subsystem 7) ----
 * DirectSound's model, which WAVEPLAY (effects and music) and Smacker are written for: a
 * device with sound buffers of PCM that play once or looping, are filled by locking a part
 * of them (a ring: the part may wrap to the start, the second pointer), and report the
 * position they play at. The primary buffer is the mix: its volume and pan act on all.
 * Volumes are in 1/100 dB (-10000..0), pan is -10000 (left)..10000 (right). On Windows
 * each call is the DirectSound call it replaces; the SDL implementation mixes the buffers
 * itself. Calls that can fail return 1 on success. */
typedef struct PlatAudio *PlatAudio; /* NULL: none */
typedef struct PlatSound *PlatSound;
typedef struct PlatWaveFormat { /* laid out like a wave file's PCM "fmt " chunk */
    uint16_t tag; /* 1 = PCM */
    uint16_t channels;
    uint32_t rate;
    uint32_t bytes_per_sec;
    uint16_t align; /* bytes per sample frame */
    uint16_t bits;
} PlatWaveFormat;
/* what a buffer can change (it also always reports its position precisely) */
#define PLAT_SOUND_VOLUME 0x1
#define PLAT_SOUND_PAN 0x2
#define PLAT_SOUND_FREQ 0x4
#define PLAT_SOUND_GLOBAL 0x8 /* keeps playing while another window has the focus */
int plat_audio_open(PlatWindow w, PlatAudio *out);
void plat_audio_close(PlatAudio a);
int plat_audio_primary(PlatAudio a, PlatSound *out); /* volume and pan only */
int plat_sound_create(PlatAudio a, const PlatWaveFormat *f, uint32_t bytes, uint32_t flags, PlatSound *out);
void plat_sound_release(PlatSound s);
int plat_sound_lock(PlatSound s, uint32_t pos, uint32_t n, void **p1, uint32_t *n1, void **p2, uint32_t *n2);
void plat_sound_unlock(PlatSound s, void *p1, uint32_t n1, void *p2, uint32_t n2);
int plat_sound_play(PlatSound s, int loop);
void plat_sound_stop(PlatSound s);
int plat_sound_playing(PlatSound s); /* 1 playing, 0 not, -1 unknown */
int plat_sound_position(PlatSound s, uint32_t *play);
void plat_sound_set_position(PlatSound s, uint32_t pos);
int plat_sound_set_volume(PlatSound s, int32_t v);
int plat_sound_volume(PlatSound s, int32_t *v);
int plat_sound_set_pan(PlatSound s, int32_t pan);
int plat_sound_pan(PlatSound s, int32_t *pan);
int plat_sound_set_frequency(PlatSound s, uint32_t hz);
int plat_sound_frequency(PlatSound s, uint32_t *hz);

/* ---- sockets (subsystem 8) ----
 * IPv4 TCP and UDP for the multiplayer module, shaped by what it does: TCP streams that
 * are connected with a timeout, or accepted, and tuned for games (no delay, a 10 s send
 * timeout); UDP with broadcast; waiting until some sockets can be read. Addresses are in
 * network byte order, ports in host byte order. On Windows each call is the Winsock code
 * the module had; the POSIX implementation uses BSD sockets. */
typedef struct PlatSocket *PlatSocket; /* NULL: none */
int plat_net_init(void); /* 1 = ok */
void plat_net_shutdown(void);
void plat_socket_close(PlatSocket s);
PlatSocket plat_tcp_connect(uint32_t ip, uint16_t port, uint32_t timeout_ms);
PlatSocket plat_tcp_listen(uint16_t port, uint16_t *actual); /* port 0: any */
PlatSocket plat_tcp_accept(PlatSocket l, uint32_t *ip);
int plat_tcp_send(PlatSocket s, const void *p, uint32_t n); /* bytes sent, <= 0 on error */
int plat_tcp_recv(PlatSocket s, void *p, uint32_t n);       /* bytes, 0 closed, < 0 error */
PlatSocket plat_udp_open(uint16_t port, int broadcast);     /* bound to port unless 0 */
int plat_udp_send(PlatSocket s, uint32_t ip, uint16_t port, const void *p, uint32_t n);
int plat_udp_recv(PlatSocket s, void *p, uint32_t n, uint32_t *ip, uint16_t *port);
uint32_t plat_net_pending(PlatSocket s); /* bytes waiting to be read */
/* waits up to ms until one of the n sockets can be read; readable[i] tells which. The
 * number of readable sockets, 0 on timeout, < 0 on error */
int plat_net_wait(const PlatSocket *s, int n, uint32_t ms, int *readable);
uint32_t plat_net_resolve(const char *host); /* "a.b.c.d" or a name; 0 if unknown */
int plat_net_host_ips(uint32_t *out, int max); /* this machine's addresses by its name */
uint32_t plat_net_route_ip(uint32_t ip, uint16_t port); /* our address towards ip (no packet is sent) */

/* ---- the rest (subsystem 9) ---- */

/* the heap: Windows' process heap (the engine's moveable global memory, kept locked, was
 * the same). zero clears new memory, also the part a reallocation adds. Never NULL for
 * size 0 */
void *plat_heap_alloc(uint32_t size, int zero);
void *plat_heap_realloc(void *p, uint32_t size, int zero); /* NULL on failure, p kept */
void plat_heap_free(void *p);                                /* NULL is fine */
uint32_t plat_heap_size(const void *p);

void plat_debug_print(const char *s); /* OutputDebugStringA */
void plat_debug_break(void);           /* DebugBreak: stops in a debugger, else ends the program */

/* a message box; the flags and results are Windows' (MB_*, ID*) */
#define PLAT_MB_OK 0
#define PLAT_MB_RETRYCANCEL 5
#define PLAT_MB_ICONHAND 0x10
#define PLAT_MB_TASKMODAL 0x2000
#define PLAT_MB_SETFOREGROUND 0x10000
#define PLAT_ID_OK 1
#define PLAT_ID_CANCEL 2
int plat_message_box(PlatWindow owner, const char *text, const char *title, uint32_t flags);

/* text as the user's locale sorts it (lstrcmpA, lstrcmpiA: -1, 0 or 1) and lower case
 * (CharLowerA on one character); Windows-1252 */
int plat_text_compare(const char *a, const char *b, int ignore_case);
int plat_char_lower(int c);

/* about the system */
uint32_t plat_sys_color(int index);                          /* GetSysColor */
void plat_memory_status(uint32_t *total_phys, uint32_t *load); /* GlobalMemoryStatus: bytes, percent */
int plat_cpu_type(void);                                     /* 386, 486 or 586 (SYSTEM_INFO's) */
uint32_t plat_os_version(void);                              /* GetVersion */
int plat_user_name(char *out, uint32_t size);                /* 0 if unknown */
void plat_last_error_text(char *out, uint32_t size);         /* the last failure, as text */

#endif
