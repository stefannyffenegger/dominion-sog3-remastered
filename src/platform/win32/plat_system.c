/* The platform layer on Windows: the heap, message boxes, debug output, the locale's text
 * comparison and what the modules ask about the system (platform.h, subsystem 9). */
#include <windows.h>
#include "platform.h"

void *plat_heap_alloc(uint32_t size, int zero) { return HeapAlloc(GetProcessHeap(), zero ? HEAP_ZERO_MEMORY : 0, size); }

void *plat_heap_realloc(void *p, uint32_t size, int zero)
{
    if (!p)
        return plat_heap_alloc(size, zero);
    return HeapReAlloc(GetProcessHeap(), zero ? HEAP_ZERO_MEMORY : 0, p, size);
}

void plat_heap_free(void *p)
{
    if (p)
        HeapFree(GetProcessHeap(), 0, p);
}

uint32_t plat_heap_size(const void *p) { return (uint32_t)HeapSize(GetProcessHeap(), 0, p); }

void plat_debug_print(const char *s) { OutputDebugStringA(s); }
void plat_debug_break(void) { DebugBreak(); }

int plat_message_box(PlatWindow owner, const char *text, const char *title, uint32_t flags)
{
    return MessageBoxA((HWND)owner, text, title, flags);
}

int plat_text_compare(const char *a, const char *b, int ignore_case)
{
    return ignore_case ? lstrcmpiA(a, b) : lstrcmpA(a, b);
}

int plat_char_lower(int c) { return (int)(uint8_t)(uintptr_t)CharLowerA((LPSTR)(uintptr_t)(uint8_t)c); }

uint32_t plat_sys_color(int index) { return GetSysColor(index); }

void plat_memory_status(uint32_t *total_phys, uint32_t *load)
{
    MEMORYSTATUS ms;
    ms.dwLength = sizeof ms;
    GlobalMemoryStatus(&ms);
    *total_phys = (uint32_t)ms.dwTotalPhys;
    *load = ms.dwMemoryLoad;
}

int plat_cpu_type(void)
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return (int)si.dwProcessorType;
}

uint32_t plat_os_version(void) { return GetVersion(); }

int plat_user_name(char *out, uint32_t size)
{
    DWORD n = size;
    return GetUserNameA(out, &n) != 0;
}

void plat_last_error_text(char *out, uint32_t size)
{
    if (!size)
        return;
    out[0] = 0;
    FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM, NULL, GetLastError(), 0x400, out, size, NULL);
}
