/* The platform layer on POSIX: the heap, debug output, message boxes and what the modules
 * ask about the system (../platform.h). The answers about the system are what Windows gives
 * under Wine, where the reference runs are made: the version of Windows 8 (what Windows
 * reports to a program without a manifest), a Pentium, the memory capped at 2 GB, Wine's
 * system colours. The text comparison is ../textsort.c. */
#include "../platform.h"
#include "ptr32.h"
#include <SDL3/SDL.h>
#include <errno.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysinfo.h>
#include <unistd.h>

/* ---- the heap: each block has its size before it (HeapSize gives the size asked for),
 * 8 bytes so that blocks stay aligned to 8 as Windows' are ---- */

#define HEAD 8

void *plat_heap_alloc(uint32_t size, int zero)
{
    uint8_t *p = zero ? calloc(1, (size_t)size + HEAD) : malloc((size_t)size + HEAD);
    if (!p)
        return NULL;
#if UINTPTR_MAX > 0xffffffffu
    if ((uintptr_t)p >> 32) /* (main_native.c keeps the heap below 4 GB: ptr32.h) */
        ptr32_fail(p);
#endif
    *(uint32_t *)p = size;
    return p + HEAD;
}

void *plat_heap_realloc(void *block, uint32_t size, int zero)
{
    if (!block)
        return plat_heap_alloc(size, zero);
    uint8_t *p = (uint8_t *)block - HEAD;
    uint32_t old = *(uint32_t *)p;
    uint8_t *q = realloc(p, (size_t)size + HEAD);
    if (!q)
        return NULL;
#if UINTPTR_MAX > 0xffffffffu
    if ((uintptr_t)q >> 32)
        ptr32_fail(q);
#endif
    if (zero && size > old)
        memset(q + HEAD + old, 0, size - old);
    *(uint32_t *)q = size;
    return q + HEAD;
}

void plat_heap_free(void *block)
{
    if (block)
        free((uint8_t *)block - HEAD);
}

uint32_t plat_heap_size(const void *block) { return block ? *(const uint32_t *)((const uint8_t *)block - HEAD) : 0xffffffffu; }

/* ---- debugging ---- */

/* OutputDebugString: to stderr when $DOMINION_DEBUG is set (as a debugger would show it) */
void plat_debug_print(const char *s)
{
    static int on = -1;
    if (on < 0)
        on = getenv("DOMINION_DEBUG") != NULL;
    if (on)
        fputs(s, stderr);
}

void plat_debug_break(void) { raise(SIGTRAP); }

/* ---- message boxes (SDL's, which also work before the window exists) ---- */

int plat_message_box(PlatWindow owner, const char *text, const char *title, uint32_t flags)
{
    (void)owner;
    SDL_MessageBoxButtonData ok[] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, PLAT_ID_OK, "OK"}};
    SDL_MessageBoxButtonData retry[] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 4 /* IDRETRY */, "Retry"},
                                        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, PLAT_ID_CANCEL, "Cancel"}};
    int is_retry = (flags & 0xf) == PLAT_MB_RETRYCANCEL;
    SDL_MessageBoxData box = {flags & PLAT_MB_ICONHAND ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION, NULL,
                              title ? title : "Error", text ? text : "", is_retry ? 2 : 1, is_retry ? retry : ok, NULL};
    int pressed = PLAT_ID_OK;
    fprintf(stderr, "%s: %s\n", box.title, box.message);
    if (getenv("DOMINION_NO_DIALOGS")) /* (tests) */
        return is_retry ? PLAT_ID_CANCEL : PLAT_ID_OK;
    if (!SDL_ShowMessageBox(&box, &pressed))
        return is_retry ? PLAT_ID_CANCEL : PLAT_ID_OK;
    return pressed;
}

/* ---- about the system ---- */

/* GetSysColor: Wine's default colours */
uint32_t plat_sys_color(int index)
{
    static const uint32_t colors[31] = {
        0xffffff, 0x956f25, 0xfa9632, 0x808080, 0xffffff, 0xffffff, 0x9e9e9e, 0x000000, 0x000000, 0x000000, 0xffffff,
        0xffffff, 0x808080, 0xfa9630, 0xffffff, 0xf5f5f5, 0xa6a6a6, 0x6a6a6a, 0x000000, 0xc8c8c8, 0xffffff, 0x6a6a6a,
        0xe3e3e3, 0x000000, 0xffffff, 0xffffff, 0xfa9630, 0xfa9632, 0x808080, 0xfa9630, 0xffffff};
    return index >= 0 && index < 31 ? colors[index] : 0;
}

/* GlobalMemoryStatus: the physical memory (capped at 2 GB, as for a 32-bit program) and the
 * share in use */
void plat_memory_status(uint32_t *total_phys, uint32_t *load)
{
    struct sysinfo si;
    if (sysinfo(&si)) {
        *total_phys = 0x7fffffffu;
        *load = 0;
        return;
    }
    uint64_t total = (uint64_t)si.totalram * si.mem_unit, avail = (uint64_t)(si.freeram + si.bufferram) * si.mem_unit;
    *total_phys = total > 0x7fffffffu ? 0x7fffffffu : (uint32_t)total;
    *load = total ? (uint32_t)((total - avail) * 100 / total) : 0;
}

int plat_cpu_type(void) { return 586; }
uint32_t plat_os_version(void) { return 0x23f00206u; } /* Windows 8: 6.2, build 9200 */

int plat_user_name(char *out, uint32_t size)
{
    const char *name = getenv("USER");
    struct passwd *pw = getpwuid(getuid());
    if (pw && pw->pw_name)
        name = pw->pw_name;
    if (!name || !size || strlen(name) + 1 > size)
        return 0;
    strcpy(out, name);
    return 1;
}

void plat_last_error_text(char *out, uint32_t size)
{
    if (size)
        snprintf(out, size, "%s\r\n", strerror(errno));
}

#if UINTPTR_MAX > 0xffffffffu
/* (ptr32.h) a pointer above 4 GB was to be stored in one of the original's 4-byte fields */
void ptr32_fail(const void *p)
{
    char m[80];
    snprintf(m, sizeof m, "ptr32: %p does not fit in a 4-byte field\n", p);
    plat_debug_print(m);
    fputs(m, stderr);
    __builtin_trap();
}
#endif
