/* The native program's start (step 3b stage 3, docs/STEP3B_NATIVE.md): what our
 * dominion.exe (main.c) does on Windows, on the platform layer. On Linux every module is
 * linked in and the engine is "loaded" like a DLL (its DllMain runs); on Windows with SDL3
 * (DOM_WINDOWS_SDL) the modules are DLLs as ever. Then the engine starts, and the message
 * loop runs with the game's service routine between messages. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include "crashlog.h"
#else
#include <fcntl.h>
#include <malloc.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <sys/file.h>
#include <unistd.h>
#endif
#include "platform.h"
#include "rtlib32.h"

uint32_t __cdecl RtStartup(void *module, uint32_t arg, const char *cmdline);
uint32_t __cdecl RtFree(void *app);
void __cdecl RtService(void *app);

#ifndef _WIN32
/* the modules linked in (tools/mkmodule.py), which plat_module_load finds by name */
extern const PlatModuleInfo dom_module_rtlib, dom_module_iso, dom_module_netplay, dom_module_waveplay, dom_module_bmpfont,
    dom_module_smacker;
const PlatModuleInfo *const plat_native_modules[] = {&dom_module_rtlib, &dom_module_iso, &dom_module_netplay,
                                                     &dom_module_waveplay, &dom_module_bmpfont, &dom_module_smacker, NULL};
#endif

static void *g_app;

/* the message loop; its result is the PLAT_WM_QUIT's wp */
static int run(void)
{
    PlatMsg msg;
    for (;;) {
        if (plat_msg_peek(&msg, NULL, 0, 0, PLAT_PEEK_REMOVE)) {
            if (msg.msg == PLAT_WM_MOUSEMOVE)
                while (plat_msg_peek(&msg, NULL, PLAT_WM_MOUSEMOVE, PLAT_WM_MOUSEMOVE, PLAT_PEEK_REMOVE))
                    ;
            if (msg.msg == PLAT_WM_QUIT)
                return (int)msg.wp;
            plat_msg_dispatch(&msg);
        } else {
            RtGameInfo *info = RtGetGameInfo(g_app);
            if (info && info->hook)
                PTR32_GET(RtGameHook, info->hook)(PTR32_GET(void *, info->ctx));
            else
                RtService(g_app);
        }
    }
}

#ifdef DOM_COVERAGE
/* the coverage build: the test scripts stop a match with SIGTERM, which would end the
 * program without its exit handlers, and so without gcov writing the counts */
#include <signal.h>
void __gcov_dump(void);
static void coverage_term(int sig)
{
    (void)sig;
    __gcov_dump();
    _exit(0);
}
#endif

#if UINTPTR_MAX > 0xffffffffu && !defined(_WIN32)
/* 64-bit (step 3c): the game keeps pointers in 4-byte fields and passes pointers to its locals
 * in 4-byte values, so main runs again on a stack below 4 GB (our threads' stacks are low
 * too: plat_thread.c) */
#define LOW_MAIN_STACK (64u << 20)
static int g_low_argc, g_on_low_stack, g_low_ret;
static char **g_low_argv;
static ucontext_t g_low_ctx, g_high_ctx;
int main(int argc, char **argv);
static void main_on_low_stack(void) { g_low_ret = main(g_low_argc, g_low_argv); }
#endif

int main(int argc, char **argv)
{
#if UINTPTR_MAX > 0xffffffffu && !defined(_WIN32)
    if (!g_on_low_stack) {
        /* all memory comes from the C library's main heap (brk), which starts after this
         * non-PIE program, below 4 GB: no allocations by mmap, no per-thread heaps (both would
         * be above it) */
        mallopt(M_MMAP_MAX, 0);
        mallopt(M_ARENA_MAX, 1);
        /* the 4 GB above: kept unmapped, so an offset that wraps on 32-bit (a "negative"
         * unsigned one) and lands there on 64-bit faults at once (ptr32.h: PTR32_OFF) */
        mmap((void *)0x100000000ull, 0x100000000ull, PROT_NONE,
             MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
        void *stack = mmap(NULL, LOW_MAIN_STACK, PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT | MAP_STACK | MAP_NORESERVE, -1, 0);
        if (stack == MAP_FAILED) {
            fputs("no memory below 4 GB for the stack\n", stderr);
            return 1;
        }
        g_on_low_stack = 1;
        g_low_argc = argc;
        g_low_argv = argv;
        getcontext(&g_low_ctx);
        g_low_ctx.uc_stack.ss_sp = stack;
        g_low_ctx.uc_stack.ss_size = LOW_MAIN_STACK;
        g_low_ctx.uc_link = &g_high_ctx;
        makecontext(&g_low_ctx, main_on_low_stack, 0);
        swapcontext(&g_high_ctx, &g_low_ctx);
        return g_low_ret;
    }
#endif
#ifdef DOM_COVERAGE
    signal(SIGTERM, coverage_term);
#endif
#ifdef _WIN32
    /* the game folder is the current directory, as a shortcut starts it; one copy runs */
    crash_log_install();
    CreateMutexA(NULL, FALSE, "dominion-sog3");
    if (GetLastError() == ERROR_ALREADY_EXISTS)
        return 1;
#else
    /* the game folder is the current directory, as a Windows shortcut starts it
     * ($DOMINION_GAME_DIR, or the program's own folder; plat_file.c finds it the same way) */
    char dir[4096];
    const char *game = getenv("DOMINION_GAME_DIR");
    if (!game || !*game) {
        ssize_t n = readlink("/proc/self/exe", dir, sizeof dir - 1);
        dir[n > 0 ? n : 0] = 0;
        char *slash = strrchr(dir, '/');
        if (slash)
            *slash = 0;
        game = dir;
    }
    if (*game && chdir(game)) {
        fprintf(stderr, "dominion: cannot enter the game folder %s\n", game);
        return 1;
    }

    /* only one copy of the game runs (with these settings: the settings folder, the C: drive
     * of plat_file.c), as the original's launcher makes sure */
    char lock_path[4200];
    const char *c = getenv("DOMINION_C_DRIVE"), *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    if (c && *c)
        snprintf(lock_path, sizeof lock_path, "%s/dominion.lock", c);
    else if (xdg && *xdg)
        snprintf(lock_path, sizeof lock_path, "%s/dominion-sog3/dominion.lock", xdg);
    else
        snprintf(lock_path, sizeof lock_path, "%s/.local/share/dominion-sog3/dominion.lock", home ? home : ".");
    int lock = open(lock_path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (lock >= 0 && flock(lock, LOCK_EX | LOCK_NB)) {
        fprintf(stderr, "dominion: the game is running already\n");
        return 1;
    }

#endif

    /* Windows' x87 precision, 53 bits (the original's C start-up set it as well); the game
     * logic's results depend on it. Threads of the layer set it too. */
    uint16_t cw;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    cw = (uint16_t)((cw & ~0x0300u) | 0x0200u);
    __asm__ volatile("fldcw %0" : : "m"(cw));

    /* the command line after the program's name, as Windows gives it */
    static char cmdline[1024];
    size_t len = 0;
    for (int i = 1; i < argc; i++) {
        size_t n = strlen(argv[i]);
        if (len + n + 2 > sizeof cmdline)
            break;
        if (len)
            cmdline[len++] = ' ';
        memcpy(cmdline + len, argv[i], n);
        len += n;
    }
    cmdline[len] = 0;

    if (!plat_module_load("Rtlib32.dll"))
        return 1;
    g_app = (void *)(uintptr_t)RtStartup(plat_program_module(), 0, cmdline);
    int result = g_app && run() ? 1 : 0;
    RtFree(g_app);
    return result;
}
