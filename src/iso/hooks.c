/* ISO_shell.r32, test-only: our game logic as a shell around the original (stage 1).
 * The engine loads it instead of ISO.R32 when DOMINION_ISO_ORIGINAL is set, for the
 * reference runs (docs/STEP3A_ISO_DATA.md).
 *
 * All exports forward to ISO_orig.dll (iso.def). Each function we have rewritten
 * is listed in ported.h; at load time the original's copy of it is patched to jump to
 * ours. So both outside callers and the engine's own internal calls run our code, and
 * the original's data stays the single copy everyone uses.
 *
 * DOMINION_ISO_ORIGINAL=ResOpenFile,ResCloseFile (or "all", or "@lo-hi" for an address range)
 * leaves those functions original, for comparing behavior. */
#include <windows.h> /* (test-only: Windows itself) */
#include "orig.h"
#include "iso.h" /* prototypes of everything in ported.h */
#include "statelog.h"

void crtcheck_run(void); /* crtcheck.c */
#include <stdarg.h>

/* Makes ISO_orig.dll a load-time dependency, so it is loaded (and its C runtime
 * initialized) before our DllMain runs. */
__declspec(dllimport) int __cdecl RtLibInit(void *, void *);
void *volatile g_keep_orig_import;

static uint32_t hex(const char **p)
{
    uint32_t v = 0;
    for (;; (*p)++) {
        char c = **p;
        if (c >= '0' && c <= '9')
            v = v * 16 + (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            v = v * 16 + (uint32_t)(c - 'a' + 10);
        else
            return v;
    }
}

/* Is name in the comma-separated list? "all" lists every name; "all,-a,-b" all but a, b;
 * "@lo-hi" (hex) every function whose original address is in [lo, hi). */
static int listed(const char *list, const char *name, uint32_t addr)
{
    for (const char *p = list; *p;) {
        if (*p == '@') {
            p++;
            uint32_t lo = hex(&p);
            if (*p == '-')
                p++;
            uint32_t hi = hex(&p);
            if (addr >= lo && addr < hi)
                return 1;
        }
        while (*p && *p != ',')
            p++;
        if (*p)
            p++;
    }
    size_t n = (size_t)lstrlenA(name);
    if (!lstrcmpA(list, "all"))
        return 1;
    if (!memcmp(list, "all,", 4)) {
        for (const char *p = list + 4; *p;) {
            const char *end = p;
            while (*end && *end != ',')
                end++;
            if (*p == '-' && (size_t)(end - p - 1) == n && !memcmp(p + 1, name, n))
                return 0;
            p = *end ? end + 1 : end;
        }
        return 1;
    }
    while (*list) {
        const char *end = list;
        while (*end && *end != ',')
            end++;
        if ((size_t)(end - list) == n && !memcmp(list, name, n))
            return 1;
        list = *end ? end + 1 : end;
    }
    return 0;
}

static void install_hooks(void)
{
    char keep[1024] = "";
    int installed = 0, skipped = 0;
    GetEnvironmentVariableA("DOMINION_ISO_ORIGINAL", keep, sizeof keep);
    for (const Hook *h = g_ported; h->func; h++) {
        uint8_t *p = ORIG(uint8_t *, h->addr);
        DWORD old;
        int32_t rel;
        if (keep[0] && listed(keep, h->name, h->addr)) {
            skipped++;
            continue;
        }
        rel = (int32_t)((uint8_t *)h->func - (p + 5));
        VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
        p[0] = 0xE9; /* jmp rel32 */
        memcpy(p + 1, &rel, 4);
        VirtualProtect(p, 5, old, &old);
        installed++;
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    statelog_install();
    rt_debug("ISO: %d functions rewritten, %d left original\n", installed, skipped);
}

/* ---- first-call tracing ----
 * DOMINION_ISO_TRACE=<file>: the file lists original addresses (hex, one per line, an optional
 * name after a space). Each listed function logs "RTLIB: first call <address> <name>" the
 * first time it runs, then is restored and runs normally. Finds the code the game uses. */
#define MAX_TRACE 4096
typedef struct Trace {
    uint8_t *at;
    uint8_t saved[5];
    char name[40];
} Trace;
static Trace *g_trace;
static uint8_t *g_thunks;

void __cdecl trace_hit(uint32_t i)
{
    Trace *t = &g_trace[i];
    DWORD old;
    VirtualProtect(t->at, 5, PAGE_EXECUTE_READWRITE, &old);
    memcpy(t->at, t->saved, 5);
    VirtualProtect(t->at, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), t->at, 5);
    rt_debug("ISO: first call %08x %s\n", (unsigned)(t->at - g_orig + ORIG_BASE), t->name);
}

static void install_trace(const char *path)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD size, got, old;
    char *text;
    uint32_t n = 0;
    if (f == INVALID_HANDLE_VALUE)
        return;
    size = GetFileSize(f, NULL);
    text = HeapAlloc(GetProcessHeap(), 0, size + 1);
    g_trace = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, MAX_TRACE * sizeof *g_trace);
    g_thunks = VirtualAlloc(NULL, MAX_TRACE * 24, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    ReadFile(f, text, size, &got, NULL);
    CloseHandle(f);
    text[got] = 0;
    for (char *p = text; *p && n < MAX_TRACE;) {
        uint32_t a = 0;
        int k = 0;
        while (*p == ' ' || *p == '\r' || *p == '\n')
            p++;
        if (*p == '0' && (p[1] == 'x' || p[1] == 'X'))
            p += 2;
        for (;; p++) {
            char c = *p;
            int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                    : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (v < 0)
                break;
            a = a * 16 + (uint32_t)v;
        }
        while (*p == ' ')
            p++;
        while (*p && *p != '\r' && *p != '\n') {
            if (k < 39)
                g_trace[n].name[k++] = *p;
            p++;
        }
        if (a >= ORIG_BASE && a < ORIG_BASE + 0x112000) {
            Trace *t = &g_trace[n];
            uint8_t *th = g_thunks + n * 24;
            int32_t rel;
            t->at = ORIG(uint8_t *, a);
            if (t->at[0] == 0xE9) /* already rewritten: not traced */
                continue;
            memcpy(t->saved, t->at, 5);
            /* pushad; push n; call trace_hit; add esp,4; popad; push at; ret */
            th[0] = 0x60;
            th[1] = 0x68;
            memcpy(th + 2, &n, 4);
            th[6] = 0xE8;
            rel = (int32_t)((uint8_t *)trace_hit - (th + 11));
            memcpy(th + 7, &rel, 4);
            th[11] = 0x83, th[12] = 0xC4, th[13] = 0x04;
            th[14] = 0x61;
            th[15] = 0x68;
            memcpy(th + 16, &t->at, 4);
            th[20] = 0xC3;
            VirtualProtect(t->at, 5, PAGE_EXECUTE_READWRITE, &old);
            t->at[0] = 0xE9;
            rel = (int32_t)(th - (t->at + 5));
            memcpy(t->at + 1, &rel, 4);
            VirtualProtect(t->at, 5, old, &old);
            n++;
        }
    }
    HeapFree(GetProcessHeap(), 0, text);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    rt_debug("ISO: tracing %d functions\n", n);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)inst;
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_keep_orig_import = (void *)RtLibInit;
        g_orig = (uint8_t *)GetModuleHandleA("ISO_orig.dll");
        if (!g_orig) {
            MessageBoxA(NULL, "ISO_orig.dll (the original game logic) is missing.", "Dominion", 0);
            return FALSE;
        }
        install_hooks();
        crtcheck_run();
        {
            char path[MAX_PATH];
            if (GetEnvironmentVariableA("DOMINION_ISO_TRACE", path, sizeof path))
                install_trace(path);
        }
    }
    return TRUE;
}

/* a function of the original as a value: its own address; its jump patch leads to ours */
void *__cdecl iso_fn(uint32_t addr) { return ORIG_PTR(addr); }

/* ---- the state log's patches of the original's code (statelog.h) ---- */

#define TICK_CALL 0x1008d375 /* in IsoMovementLoop: call <the tick's game logic> */

/* the original's movement loop calls the tick through the state log's stub */
void statelog_shell_tick(void(__stdcall *stub)(uint8_t *iso))
{
    uint8_t *p = ORIG(uint8_t *, TICK_CALL);
    if (p[0] != 0xE8)
        return;
    int32_t rel = (int32_t)((uint8_t *)stub - (p + 5));
    DWORD old;
    VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    memcpy(p + 1, &rel, 4);
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

/* points a module's import of winmm's timeGetTime at the virtual clock */
static void patch_import(HMODULE mod, uint32_t (*virtual_time)(void))
{
    uint8_t *base = (uint8_t *)mod;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress)
        return;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); d->Name; d++) {
        if (lstrcmpiA((char *)(base + d->Name), "winmm.dll"))
            continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *iat = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, iat++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))
                continue;
            IMAGE_IMPORT_BY_NAME *n = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
            if (lstrcmpA((char *)n->Name, "timeGetTime"))
                continue;
            DWORD old;
            VirtualProtect(&iat->u1.Function, sizeof iat->u1.Function, PAGE_READWRITE, &old);
            iat->u1.Function = (uintptr_t)virtual_time;
            VirtualProtect(&iat->u1.Function, sizeof iat->u1.Function, old, &old);
        }
    }
}

/* When the original IsoDisplayLoop runs (left original, e.g. DOMINION_ISO_ORIGINAL=all), its
 * frames drive the clock too: its entry jumps to a stub that advances the clock, runs its first
 * three instructions (push ebp; mov ebp, esp; sub esp, 0xd8) and goes on after them. So
 * reference runs can be wholly original. Ours advances the clock itself. */
static void clock_original_frames(void)
{
    static const uint8_t prologue[9] = {0x55, 0x8b, 0xec, 0x81, 0xec, 0xd8, 0x00, 0x00, 0x00};
    uint8_t *entry = ORIG(uint8_t *, 0x100065c3);
    if (memcmp(entry, prologue, sizeof prologue))
        return; /* ours (patched) or not the expected code */
    uint8_t *stub = VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stub)
        return;
    int32_t rel;
    stub[0] = 0xe8; /* call statelog_frame */
    rel = (int32_t)((uint8_t *)statelog_frame - (stub + 5));
    memcpy(stub + 1, &rel, 4);
    memcpy(stub + 5, prologue, sizeof prologue);
    stub[14] = 0xe9; /* jmp entry + 9 */
    rel = (int32_t)((entry + 9) - (stub + 19));
    memcpy(stub + 15, &rel, 4);
    DWORD old;
    VirtualProtect(entry, 5, PAGE_EXECUTE_READWRITE, &old);
    entry[0] = 0xe9;
    rel = (int32_t)(stub - (entry + 5));
    memcpy(entry + 1, &rel, 4);
    VirtualProtect(entry, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
}

void statelog_shell_clock(uint32_t (*virtual_time)(void))
{
    patch_import(GetModuleHandleA("ISO_orig.dll"), virtual_time);
    clock_original_frames();
}
