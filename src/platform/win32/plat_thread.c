/* The platform layer on Windows: time, timers, threads, locks and events
 * (../platform.h). Each function is the Windows call the modules made before. */
#include "../platform.h"
#include <windows.h>
#include <mmsystem.h>

typedef char mutex_size_check[sizeof(PlatMutex) == sizeof(CRITICAL_SECTION) ? 1 : -1];
typedef char date_size_check[sizeof(PlatDateTime) == sizeof(SYSTEMTIME) ? 1 : -1];

static uint32_t (*g_time_fn)(void);

uint32_t plat_time_ms(void) { return g_time_fn ? g_time_fn() : timeGetTime(); }
uint32_t plat_time_real_ms(void) { return timeGetTime(); }
void plat_time_override(uint32_t (*fn)(void)) { g_time_fn = fn; }
uint32_t plat_tick_count(void) { return GetTickCount(); }
void plat_sleep(uint32_t ms) { Sleep(ms); }
uint32_t plat_process_id(void) { return GetCurrentProcessId(); }

uint32_t plat_perf_low(void)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (uint32_t)t.LowPart;
}

int32_t plat_unix_time(void)
{
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    return (int32_t)((((uint64_t)ft.dwHighDateTime << 32 | ft.dwLowDateTime) - 116444736000000000ull) / 10000000u);
}

void plat_local_time(PlatDateTime *t) { GetLocalTime((SYSTEMTIME *)t); }

static void CALLBACK timer_proc(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR dw1, DWORD_PTR dw2)
{
    (void)id, (void)msg, (void)dw1, (void)dw2;
    ((void (*)(void))user)();
}

uint32_t plat_timer_once(uint32_t ms, void (*fn)(void))
{
    return timeSetEvent(ms, 1, timer_proc, (DWORD_PTR)fn, TIME_ONESHOT);
}

void plat_timer_cancel(uint32_t id) { timeKillEvent(id); }

PlatThread plat_thread_start(PlatThreadFn fn, void *arg)
{
    return (PlatThread)CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)fn, arg, 0, NULL);
}

int plat_thread_wait(PlatThread t, uint32_t ms) { return WaitForSingleObject((HANDLE)t, ms) == WAIT_OBJECT_0; }

int plat_thread_exit_code(PlatThread t, uint32_t *code)
{
    DWORD c;
    if (!GetExitCodeThread((HANDLE)t, &c) || c == STILL_ACTIVE)
        return 0;
    *code = c;
    return 1;
}

void plat_thread_exit(uint32_t code) { ExitThread(code); }
void plat_thread_kill(PlatThread t) { TerminateThread((HANDLE)t, 0); }
void plat_thread_close(PlatThread t) { CloseHandle((HANDLE)t); }

void plat_mutex_init(PlatMutex *m) { InitializeCriticalSection((CRITICAL_SECTION *)m); }
void plat_mutex_lock(PlatMutex *m) { EnterCriticalSection((CRITICAL_SECTION *)m); }
void plat_mutex_unlock(PlatMutex *m) { LeaveCriticalSection((CRITICAL_SECTION *)m); }
void plat_mutex_destroy(PlatMutex *m) { DeleteCriticalSection((CRITICAL_SECTION *)m); }

PlatEvent plat_event_create(int manual_reset) { return (PlatEvent)CreateEventA(NULL, manual_reset, FALSE, NULL); }
void plat_event_set(PlatEvent e) { SetEvent((HANDLE)e); }
int plat_event_wait(PlatEvent e, uint32_t ms) { return WaitForSingleObject((HANDLE)e, ms) == WAIT_OBJECT_0; }
void plat_event_close(PlatEvent e) { CloseHandle((HANDLE)e); }

int plat_event_wait_any(int n, PlatEvent *e, uint32_t ms)
{
    DWORD r = WaitForMultipleObjects((DWORD)n, (const HANDLE *)e, FALSE, ms);
    return r < WAIT_OBJECT_0 + (DWORD)n ? (int)(r - WAIT_OBJECT_0) : -1;
}

uint32_t plat_tls_alloc(void) { return TlsAlloc(); }
void plat_tls_free(uint32_t slot) { TlsFree(slot); }
void *plat_tls_get(uint32_t slot) { return TlsGetValue(slot); }
void plat_tls_set(uint32_t slot, void *value) { TlsSetValue(slot, value); }

int32_t plat_atomic_xchg(volatile int32_t *p, int32_t v) { return InterlockedExchange((volatile LONG *)p, v); }
int32_t plat_atomic_cas(volatile int32_t *p, int32_t v, int32_t expected)
{
    return InterlockedCompareExchange((volatile LONG *)p, v, expected);
}

/* ---- memory and modules ---- */

void *plat_mem_alloc_at(void *addr, uint32_t size)
{
    return VirtualAlloc(addr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
}

void plat_mem_free(void *p)
{
    if (p)
        VirtualFree(p, 0, MEM_RELEASE);
}

int plat_mem_readable(const void *p, uint32_t size) { return !IsBadReadPtr(p, size); }

int plat_mem_protect(void *p, uint32_t size, uint32_t prot)
{
    static const DWORD win[8] = {PAGE_NOACCESS, PAGE_READONLY, PAGE_READWRITE, PAGE_READWRITE,
                                 PAGE_EXECUTE, PAGE_EXECUTE_READ, PAGE_EXECUTE_READWRITE, PAGE_EXECUTE_READWRITE};
    DWORD old;
    return VirtualProtect(p, size, win[prot & 7], &old) != 0;
}

uint32_t plat_image_path(const void *module, char *buf, uint32_t n); /* peimage.c */

uint32_t plat_module_path(const void *module, char *buf, uint32_t n)
{
    uint32_t len = plat_image_path(module, buf, n);
    return len ? len : GetModuleFileNameA((HMODULE)module, buf, n);
}

uint32_t plat_module_path_of(const void *addr, char *buf, uint32_t n)
{
    HMODULE m;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (const char *)addr, &m))
        return 0;
    return GetModuleFileNameA(m, buf, n);
}

/* with the system's message box about a missing file turned off, as the engine had it */
PlatModule plat_module_load(const char *name)
{
    UINT mode = SetErrorMode(SEM_NOOPENFILEERRORBOX);
    HMODULE m = LoadLibraryA(name);
    SetErrorMode(mode);
    return (PlatModule)m;
}
void *plat_program_module(void) { return GetModuleHandleA(NULL); }
void *plat_module_symbol(PlatModule m, const char *name) { return (void *)GetProcAddress((HMODULE)m, name); }
void plat_module_free(PlatModule m) { FreeLibrary((HMODULE)m); }
