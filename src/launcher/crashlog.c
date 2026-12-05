/* Windows: a crash writes crash.txt into the game folder (both launchers, crashlog.h) */
#include <windows.h>
#include <stdint.h>
#include "crashlog.h"

/* A crash writes crash.txt into the game folder: what happened, the registers, where our
 * modules are, and the top of the stack (its return addresses lead to our functions) */
static void put(HANDLE f, const char *s)
{
    DWORD done;
    WriteFile(f, s, (DWORD)lstrlenA(s), &done, NULL);
}

static LONG WINAPI crash_log(EXCEPTION_POINTERS *e)
{
    static const char *const names[] = {"dominion.exe", "Rtlib32.dll", "ISO.R32", "NETPLAY.R32", "WAVEPLAY.R32",
                                        "BmpFont.r32", "Smacker.r32", "platform.dll", "SDL3.dll", "ddraw.dll",
                                        "dsound.dll", "ntdll.dll", "kernel32.dll", "user32.dll"};
    char line[256];
    HANDLE f = CreateFileA("crash.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD *r = e->ExceptionRecord;
    const CONTEXT *c = e->ContextRecord;
    wsprintfA(line, "exception %08lx at %08lx (%lu: %08lx %08lx), thread %lu\r\n", r->ExceptionCode,
              (DWORD)(uintptr_t)r->ExceptionAddress, r->NumberParameters, (DWORD)r->ExceptionInformation[0],
              (DWORD)r->ExceptionInformation[1], GetCurrentThreadId());
    put(f, line);
    wsprintfA(line, "eip %08lx esp %08lx ebp %08lx eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx\r\n",
              c->Eip, c->Esp, c->Ebp, c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi);
    put(f, line);
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++) {
        HMODULE m = GetModuleHandleA(names[i]);
        if (m) {
            wsprintfA(line, "module %08lx %s\r\n", (DWORD)(uintptr_t)m, names[i]);
            put(f, line);
        }
    }
    const DWORD *sp = (const DWORD *)(uintptr_t)c->Esp;
    for (int i = 0; i < 512; i += 8) {
        if (IsBadReadPtr(sp + i, 32))
            break;
        wsprintfA(line, "%08lx: %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx\r\n", (DWORD)(uintptr_t)(sp + i), sp[i],
                  sp[i + 1], sp[i + 2], sp[i + 3], sp[i + 4], sp[i + 5], sp[i + 6], sp[i + 7]);
        put(f, line);
    }
    CloseHandle(f);
    return EXCEPTION_CONTINUE_SEARCH;
}

void crash_log_install(void) { SetUnhandledExceptionFilter(crash_log); }
