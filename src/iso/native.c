/* Our ISO.R32: the whole game logic, rewritten (step 3a, docs/STEP3A_ISO_DATA.md).
 *
 * The original game logic stays in the game folder as ISO_orig.dll, but none of its code
 * runs: it is mapped as data (no imports resolved, no entry point called). Its .data
 * section is the game logic's globals, used in place (writable, copy-on-write, already
 * relocated): G() and ORIG_PTR() name them by the original's addresses. Its .rdata holds
 * the strings and tables. Its code is made non-executable, so a jump into it faults at
 * once. The function addresses stored in its data (handler tables and such) are rewritten
 * to ours here, and FN() gives ours too. Every export is ours (iso_native.def).
 *
 * The test-only ISO_shell.r32 (hooks.c) still runs on the original's code, for the
 * reference runs. */
#include "orig.h"
#include "iso.h"
#include "statelog.h"

const int g_iso_native = 1;

static uint32_t *g_by_addr; /* indexes into g_ported, sorted by original address */

static void sort_index(void)
{
    g_by_addr = HeapAlloc(GetProcessHeap(), 0, g_ported_count * sizeof *g_by_addr);
    for (uint32_t i = 0; i < g_ported_count; i++)
        g_by_addr[i] = i;
    /* (a simple insertion sort: about 1,800 entries, sorted once) */
    for (uint32_t i = 1; i < g_ported_count; i++) {
        uint32_t v = g_by_addr[i], j = i;
        while (j && g_ported[g_by_addr[j - 1]].addr > g_ported[v].addr) {
            g_by_addr[j] = g_by_addr[j - 1];
            j--;
        }
        g_by_addr[j] = v;
    }
}

/* our function for the original's function at `addr`, or NULL */
static void *ported_at(uint32_t addr)
{
    uint32_t lo = 0, hi = g_ported_count;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        uint32_t a = g_ported[g_by_addr[mid]].addr;
        if (a == addr)
            return g_ported[g_by_addr[mid]].func;
        if (a < addr)
            lo = mid + 1;
        else
            hi = mid;
    }
    return NULL;
}

void *__cdecl iso_fn(uint32_t addr)
{
    void *f = ported_at(addr);
    if (!f) {
        rt_debug("ISO: no rewrite of the original's function %08x\n", (unsigned)addr);
        return ORIG_PTR(addr); /* (its code is not executable: a call faults) */
    }
    return f;
}

/* the original's section `name`: its address and size */
static uint8_t *section(const char *name, uint32_t *size)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(g_orig + ((IMAGE_DOS_HEADER *)g_orig)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++)
        if (!memcmp(s->Name, name, (size_t)lstrlenA(name) + 1 > 8 ? 8 : (size_t)lstrlenA(name) + 1)) {
            *size = s->Misc.VirtualSize;
            return g_orig + s->VirtualAddress;
        }
    *size = 0;
    return NULL;
}

/* Every function address stored in the original's data and tables (found through its
 * relocation table) is rewritten to our function. Addresses of functions we don't have
 * (its C library's own tables) stay; calling one would fault. */
static void rewrite_code_pointers(void)
{
    uint32_t text_size, rewritten = 0, left = 0;
    uint8_t *text = section(".text", &text_size);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(g_orig + ((IMAGE_DOS_HEADER *)g_orig)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    uint8_t *p = g_orig + dir.VirtualAddress, *end = p + dir.Size;
    while (p < end) {
        IMAGE_BASE_RELOCATION *b = (IMAGE_BASE_RELOCATION *)p;
        if (!b->SizeOfBlock)
            break;
        uint16_t *e = (uint16_t *)(b + 1);
        uint32_t n = (b->SizeOfBlock - sizeof *b) / 2;
        for (uint32_t i = 0; i < n; i++) {
            if (e[i] >> 12 != IMAGE_REL_BASED_HIGHLOW)
                continue;
            uint8_t *site = g_orig + b->VirtualAddress + (e[i] & 0xfff);
            if (site >= text && site < text + text_size)
                continue; /* inside the original's code: never runs */
            uint8_t *v = *(uint8_t **)site;
            if (v < text || v >= text + text_size)
                continue; /* not a function address */
            void *ours = ported_at((uint32_t)(v - g_orig) + ORIG_BASE);
            if (!ours) {
                left++;
                continue;
            }
            DWORD old;
            VirtualProtect(site, 4, PAGE_READWRITE, &old);
            *(void **)site = ours;
            VirtualProtect(site, 4, old == PAGE_WRITECOPY || old == PAGE_EXECUTE_WRITECOPY ? PAGE_READWRITE : old, &old);
            rewritten++;
        }
        p += b->SizeOfBlock;
    }
    rt_debug("ISO: %u function addresses in the original's data rewritten, %u left\n", rewritten, left);
}

static BOOL map_original(HINSTANCE inst)
{
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(inst, path, MAX_PATH);
    while (n && path[n - 1] != '\\' && path[n - 1] != '/')
        n--;
    if (n + sizeof "ISO_orig.dll" > MAX_PATH)
        return FALSE;
    lstrcpyA(path + n, "ISO_orig.dll");
    g_orig = (uint8_t *)LoadLibraryExA(path, NULL, DONT_RESOLVE_DLL_REFERENCES);
    return g_orig != NULL;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    if (!map_original(inst)) {
        MessageBoxA(NULL, "ISO_orig.dll (the original game logic's data) is missing.", "Dominion", 0);
        return FALSE;
    }
    sort_index();
    rewrite_code_pointers();
    uint32_t text_size;
    uint8_t *text = section(".text", &text_size);
    DWORD old;
    if (text)
        VirtualProtect(text, text_size, PAGE_READONLY, &old);
    /* what the original's start-up did besides its C library: the 53-bit x87 precision
     * (its _fpmath, __setdefaultprecision) and the module handle (0x10060cfd) */
    uint16_t cw;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    cw = (uint16_t)((cw & ~0x0300u) | 0x0200u);
    __asm__ volatile("fldcw %0" : : "m"(cw));
    G(HMODULE, 0x1017c580) = inst;
    statelog_install();
    return TRUE;
}
