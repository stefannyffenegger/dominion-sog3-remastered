/* Our ISO.R32: the whole game logic, rewritten (step 3a, docs/STEP3A_ISO_DATA.md).
 *
 * The original game logic stays in the game folder as ISO_orig.dll, but none of its code
 * runs: it is mapped as data by our own loader (platform.h: no imports resolved, no entry
 * point called). Its .data section is the game logic's globals, used in place (writable,
 * already relocated): G() and ORIG_PTR() name them by the original's addresses. Its .rdata holds
 * the strings and tables. Its code is made non-executable, so a jump into it faults at
 * once. The function addresses stored in its data (handler tables and such) are rewritten
 * to ours here, and FN() gives ours too. Every export is ours (iso_native.def).
 *
 * The test-only ISO_shell.r32 (hooks.c) still runs on the original's code, for the
 * reference runs. */
#include "orig.h"
#include "iso.h"
#include "statelog.h"
#include "platform.h"
#include "strfmt.h"

/* the original's code never runs here: nothing to patch (statelog.h) */
void statelog_shell_tick(void(__stdcall *stub)(uint8_t *iso)) { (void)stub; }
void statelog_shell_clock(uint32_t (*virtual_time)(void)) { (void)virtual_time; }

static uint32_t *g_by_addr; /* indexes into g_ported, sorted by original address */

static void sort_index(void)
{
    g_by_addr = plat_mem_alloc_at(NULL, g_ported_count * sizeof *g_by_addr);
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

/* Every function address stored in the original's data and tables (found through its
 * relocation table) is rewritten to our function. Addresses of functions we don't have
 * (its C library's own tables) stay; calling one would fault. */
typedef struct {
    uint8_t *text;
    uint32_t text_size, rewritten, left;
} Rewrite;

static void rewrite_site(uint8_t *site, void *ctx)
{
    Rewrite *r = ctx;
    if (site >= r->text && site < r->text + r->text_size)
        return; /* inside the original's code: never runs */
    uint8_t *v = PTR32_AT(uint8_t *, site, 0);
    if (v < r->text || v >= r->text + r->text_size)
        return; /* not a function address */
    void *ours = ported_at((uint32_t)(v - g_orig) + ORIG_BASE);
    if (!ours) {
        r->left++;
        return;
    }
    PTR32_AT_SET(void *, site, 0, ours);
    r->rewritten++;
}

static void rewrite_code_pointers(void)
{
    Rewrite r = {0};
    r.text = plat_image_section(g_orig, ".text", &r.text_size);
    plat_image_unprotect(g_orig);
    plat_image_relocations(g_orig, rewrite_site, &r);
    plat_image_protect(g_orig); /* (its code stays only readable: a jump into it faults) */
    rt_debug("ISO: %u function addresses in the original's data rewritten, %u left\n", r.rewritten, r.left);
}

static BOOL map_original(HINSTANCE inst)
{
    char path[MAX_PATH];
    uint32_t n = plat_module_path(inst, path, MAX_PATH);
    while (n && path[n - 1] != '\\' && path[n - 1] != '/')
        n--;
    if (n + sizeof "ISO_orig.dll" > MAX_PATH)
        return FALSE;
    str_copy(path + n, "ISO_orig.dll");
    g_orig = plat_image_map(path);
    return g_orig != NULL;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    if (!map_original(inst)) {
        plat_message_box(NULL, "ISO_orig.dll (the original game logic's data) is missing.", "Dominion", 0);
        return FALSE;
    }
    sort_index();
    rewrite_code_pointers();
    /* what the original's start-up did besides its C library: the 53-bit x87 precision
     * (its _fpmath, __setdefaultprecision) and the module handle (0x10060cfd) */
    uint16_t cw;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    cw = (uint16_t)((cw & ~0x0300u) | 0x0200u);
    __asm__ volatile("fldcw %0" : : "m"(cw));
    GP_SET(HMODULE, 0x1017c580, inst);
    statelog_install();
    return TRUE;
}
