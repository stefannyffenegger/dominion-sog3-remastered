/* imagecheck.exe DLL...: maps each DLL with Windows' loader (LoadLibraryEx with
 * DONT_RESOLVE_DLL_REFERENCES) and with ours (plat_image_map), and compares the whole
 * image, every resource and every string (LoadStringA against plat_image_string).
 * Run under Wine on the original files (docs/STEP3B_NATIVE.md, subsystem 3). */
#include <windows.h>
#include "platform.h"

static void say(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = wvsprintfA(buf, fmt, ap);
    va_end(ap);
    DWORD done;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), buf, (DWORD)n, &done, NULL);
}

static int g_bad;
static const uint8_t *g_ours;

static BOOL CALLBACK each_name(HMODULE m, LPCSTR type, LPSTR name, LONG_PTR count)
{
    if (!IS_INTRESOURCE(type) || !IS_INTRESOURCE(name))
        return TRUE; /* the game's originals use numbers only */
    HRSRC r = FindResourceA(m, name, type);
    const uint8_t *w = LockResource(LoadResource(m, r));
    DWORD wsize = SizeofResource(m, r);
    uint32_t osize = 0;
    const uint8_t *o = plat_image_resource(g_ours, (uint32_t)(uintptr_t)type, (uint32_t)(uintptr_t)name, &osize);
    if (!o || osize != wsize || memcmp(o, w, wsize)) {
        say("  resource %u/%u differs\n", (unsigned)(uintptr_t)type, (unsigned)(uintptr_t)name);
        g_bad++;
    }
    (*(int *)count)++;
    return TRUE;
}

static BOOL CALLBACK each_type(HMODULE m, LPSTR type, LONG_PTR count)
{
    EnumResourceNamesA(m, type, each_name, count);
    return TRUE;
}

static void add_delta(uint8_t *site, void *ctx)
{
    *(uint32_t *)site += *(uint32_t *)ctx;
}

static void check(const char *path)
{
    say("%s\n", path);
    /* the images: Windows' first, copied, freed; then ours, at the same base */
    uint8_t *w = (uint8_t *)LoadLibraryExA(path, NULL, DONT_RESOLVE_DLL_REFERENCES);
    if (!w) {
        say("  Windows can't load it\n");
        g_bad++;
        return;
    }
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(w + ((IMAGE_DOS_HEADER *)w)->e_lfanew);
    DWORD size = nt->OptionalHeader.SizeOfImage;
    uint8_t *copy = VirtualAlloc(NULL, size, MEM_COMMIT, PAGE_READWRITE);
    memcpy(copy, w, size);
    uint8_t *wbase = w;
    FreeLibrary((HMODULE)w);
    const uint8_t *o = plat_image_map(path);
    if (!o) {
        say("  ours can't map it\n");
        g_bad++;
        return;
    }
    g_ours = o;
    if (o != wbase) { /* both relocated (the base is taken): move Windows' copy to ours */
        say("  at %p, Windows' at %p\n", o, wbase);
        uint32_t delta = (uint32_t)(uintptr_t)o - (uint32_t)(uintptr_t)wbase;
        plat_image_relocations(copy, add_delta, &delta);
    }
    {
        DWORD diff = 0, first = 0;
        for (DWORD i = 0; i < size; i++)
            if (o[i] != copy[i] && !diff++)
                first = i;
        say("  image: %u bytes, %u differ (first at %x)\n", (unsigned)size, (unsigned)diff, (unsigned)first);
        g_bad += diff != 0;
    }
    /* resources and strings: Windows' copy again (relocated, which they don't depend on) */
    HMODULE m = LoadLibraryExA(path, NULL, DONT_RESOLVE_DLL_REFERENCES);
    int count = 0;
    EnumResourceTypesA(m, each_type, (LONG_PTR)&count);
    say("  %d resources compared\n", count);
    int strings = 0, sdiff = 0;
    for (uint32_t id = 0; id < 0x10000; id++) {
        char a[1024], b[1024];
        int na = LoadStringA(m, id, a, sizeof a), nb = plat_image_string(o, id, b, sizeof b);
        strings += na > 0;
        if (na != nb || (na && memcmp(a, b, (size_t)na + 1))) {
            if (!sdiff++)
                say("  string %u differs: %d \"%s\" against %d \"%s\"\n", (unsigned)id, na, a, nb, b);
        }
        /* short buffers cut the same way */
        na = LoadStringA(m, id, a, 5), nb = plat_image_string(o, id, b, 5);
        if (na != nb || memcmp(a, b, (size_t)(na + 1)))
            sdiff++;
    }
    say("  %d strings, %d differences\n", strings, sdiff);
    g_bad += sdiff != 0;
    char p[MAX_PATH];
    plat_module_path(o, p, sizeof p);
    if (lstrcmpA(p, path)) {
        say("  module path \"%s\"\n", p);
        g_bad++;
    }
}

void __stdcall check_entry(void)
{
    int argc;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; i++) {
        char path[MAX_PATH];
        WideCharToMultiByte(CP_ACP, 0, argv[i], -1, path, sizeof path, NULL, NULL);
        check(path);
    }
    say(g_bad ? "FAILED\n" : "passed\n");
    ExitProcess(g_bad != 0);
}
