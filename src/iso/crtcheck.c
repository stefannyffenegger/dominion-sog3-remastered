/* DOMINION_ISO_CRTCHECK=<Windows path>: at start-up, our copies of the C library functions
 * (crt.c) are run side by side with the original's (still present in the shell) on many
 * inputs, and every difference is written to the file, then "crtcheck: N differences".
 * Math results are compared as 80-bit values; qsort on arrays with many equal keys, where
 * an unstable sort shows its order. Only for the shell (step 3a); remove with the original. */
#include <windows.h> /* (test-only: Windows itself) */
#include <stdarg.h>
#include "iso_core.h"
#include "crt.h"

typedef long double(__cdecl *math1)(double);
typedef long double(__cdecl *math2)(double, double);

static HANDLE g_out;
static int g_diffs;

static void say(const char *fmt, ...)
{
    char line[300];
    va_list ap;
    va_start(ap, fmt);
    wvsprintfA(line, fmt, ap);
    va_end(ap);
    DWORD done;
    WriteFile(g_out, line, (DWORD)lstrlenA(line), &done, NULL);
}

static int same80(long double a, long double b) { return !memcmp(&a, &b, 10); }

static void dump80(const char *what, double x, double y, long double a, long double b)
{
    const uint16_t *p = (const uint16_t *)&a, *q = (const uint16_t *)&b;
    const int32_t *xi = (const int32_t *)&x, *yi = (const int32_t *)&y;
    say("%s(%08x%08x, %08x%08x): original %04x%04x%04x%04x%04x ours %04x%04x%04x%04x%04x\r\n", what, xi[1], xi[0],
        yi[1], yi[0], p[4], p[3], p[2], p[1], p[0], q[4], q[3], q[2], q[1], q[0]);
    g_diffs++;
}

static uint32_t g_seed = 12345;
static uint32_t next(void) { return g_seed = g_seed * 1103515245u + 12345u; }

/* inputs: small integers and their ratios (what the game passes), plus random doubles */
static double input(int i, double lo, double hi)
{
    if (i < 200)
        return lo + (hi - lo) * i / 199.0;
    if (i < 400)
        return (double)(int32_t)(next() % 2001) - 1000.0;
    return lo + (hi - lo) * (double)(next() >> 8) / 16777216.0;
}

static void check1(const char *name, uint32_t addr, math1 ours, double lo, double hi)
{
    math1 orig = ORIG(math1, addr);
    for (int i = 0; i < 3000; i++) {
        double x = input(i, lo, hi);
        long double a = orig(x), b = ours(x);
        if (!same80(a, b) && g_diffs < 200)
            dump80(name, x, 0, a, b);
    }
}

static void check2(const char *name, uint32_t addr, math2 ours, double lo, double hi)
{
    math2 orig = ORIG(math2, addr);
    for (int i = 0; i < 4000; i++) {
        double x = input(i, lo, hi), y = input((i * 7 + 3) % 4000, lo, hi);
        if (i % 5 == 0)
            y = (double)(int32_t)(next() % 401) - 200.0, x = (double)(int32_t)(next() % 401) - 200.0;
        long double a = orig(x, y), b = ours(x, y);
        if (!same80(a, b) && g_diffs < 200)
            dump80(name, x, y, a, b);
    }
}

static int __cdecl by_key(const void *a, const void *b) { return *(const int16_t *)a - *(const int16_t *)b; }

void crtcheck_run(void)
{
    char path[MAX_PATH];
    if (!GetEnvironmentVariableA("DOMINION_ISO_CRTCHECK", path, sizeof path))
        return;
    g_out = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
    if (g_out == INVALID_HANDLE_VALUE)
        return;
    check1("sqrt", 0x100f4dd0, crt_sqrt, 0.0, 2000000.0);
    check1("sin", 0x100f74e0, crt_sin, -10.0, 10.0);
    check1("cos", 0x100f74ea, crt_cos, -10.0, 10.0);
    check1("asin", 0x100f7490, crt_asin, -1.0, 1.0);
    check1("acos", 0x100f749a, crt_acos, -1.0, 1.0);
    check1("floor", 0x100f7680, crt_floor, -1000.0, 1000.0);
    check1("ceil", 0x100f7510, crt_ceil, -1000.0, 1000.0);
    check2("atan2", 0x100f74a8, crt_atan2, -1000.0, 1000.0);
    check2("hypot", 0x100f4fc0, crt_hypot, -1000.0, 1000.0);

    /* rand: the same sequences after the same seeds (each side has its own state) */
    for (uint32_t s = 0; s < 50; s++) {
        ORIG(void(__cdecl *)(uint32_t), 0x100f4d60)(s * 7919u);
        crt_srand(s * 7919u);
        for (int i = 0; i < 1000; i++) {
            int a = ORIG(int(__cdecl *)(void), 0x100f4d80)(), b = crt_rand();
            if (a != b && g_diffs < 200) {
                say("rand seed %u step %d: original %d ours %d\r\n", s * 7919u, i, a, b);
                g_diffs++;
            }
        }
    }

    /* qsort: records of a key and an index, many equal keys */
    for (int t = 0; t < 300; t++) {
        int16_t a[2 * 300], b[2 * 300];
        int n = 1 + (int)(next() % 300), keys = 1 + (int)(next() % 20);
        for (int i = 0; i < n; i++) {
            a[i * 2] = b[i * 2] = (int16_t)(next() % (uint32_t)keys);
            a[i * 2 + 1] = b[i * 2 + 1] = (int16_t)i;
        }
        ORIG(void(__cdecl *)(void *, size_t, size_t, void *), 0x100f57d0)(a, (size_t)n, 4, (void *)by_key);
        crt_qsort(b, (size_t)n, 4, (void *)by_key);
        if (memcmp(a, b, (size_t)n * 4) && g_diffs < 200) {
            say("qsort test %d (%d items, %d keys) orders differently\r\n", t, n, keys);
            g_diffs++;
        }
    }

    /* sprintf with the game's formats */
    static const char *const fmts[] = {"[FPS:%-3.3d][PNG:%4.4d][NMOV:%3.3d][COL:%2.2d][DSP:%3.3d][WPN:%2.2d]",
                                       "Player %s tables wrong!", "Local system build of unit type %d failed.",
                                       "%5d|%-5d|%05d|%x|%X|%+d|% d|%.0d|%3.1d", "%s|%10s|%-10s|%.3s"};
    for (int f = 0; f < 5; f++)
        for (int i = 0; i < 200; i++) {
            char a[400], b[400];
            int32_t v[9];
            for (int k = 0; k < 9; k++)
                v[k] = i < 50 ? i - 25 : (int32_t)next();
            const char *str = i % 3 ? "Commander" : "";
            if (f == 1 || f == 4) {
                ORIG(int(__cdecl *)(char *, const char *, ...), 0x100f6f40)(a, fmts[f], str, str, str, str);
                crt_sprintf(b, fmts[f], str, str, str, str);
            } else {
                ORIG(int(__cdecl *)(char *, const char *, ...), 0x100f6f40)(a, fmts[f], v[0], v[1], v[2], v[3], v[4],
                                                                         v[5], v[6], v[7], v[8]);
                crt_sprintf(b, fmts[f], v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]);
            }
            if (lstrcmpA(a, b) && g_diffs < 200) {
                say("sprintf \"%s\": original \"%s\" ours \"%s\"\r\n", fmts[f], a, b);
                g_diffs++;
            }
        }

    /* atoi, strcmpi, strtok */
    static const char *const nums[] = {"0", "42", "-17", "  +8x", "\t99", "2147483647", "4294967295", "-2147483648", "", "abc"};
    for (int i = 0; i < 10; i++) {
        int a = ORIG(int(__cdecl *)(const char *), 0x100f6260)(nums[i]), b = crt_atoi(nums[i]);
        if (a != b) {
            say("atoi \"%s\": original %d ours %d\r\n", nums[i], a, b);
            g_diffs++;
        }
    }
    static const char *const words[] = {"Abc", "abc", "ABD", "ab", "", "Zeta", "zet[", "_x"};
    for (int i = 0; i < 8; i++)
        for (int j = 0; j < 8; j++) {
            int a = ORIG(int(__cdecl *)(const char *, const char *), 0x100f5680)(words[i], words[j]);
            int b = crt_strcmpi(words[i], words[j]);
            if ((a > 0) != (b > 0) || (a < 0) != (b < 0)) {
                say("strcmpi \"%s\" \"%s\": original %d ours %d\r\n", words[i], words[j], a, b);
                g_diffs++;
            }
        }
    say("crtcheck: %d differences\r\n", g_diffs);
    CloseHandle(g_out);
}
