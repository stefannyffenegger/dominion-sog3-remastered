/* strcheck.exe: our string and rectangle helpers (src/common/strfmt.c), the platform
 * layer's text comparison, and our own comparison for the POSIX layer
 * (src/platform/textsort.c, built in as our_text_compare) against user32's own. Run under
 * Wine. */
#include <windows.h>
#include "strfmt.h"
#include "platform.h"

static int g_bad, g_count;
static void say(const char *s)
{
    DWORD done;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s, (DWORD)lstrlenA(s), &done, NULL);
    HANDLE f = CreateFileA("strcheck.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        WriteFile(f, s, (DWORD)lstrlenA(s), &done, NULL);
        CloseHandle(f);
    }
}
static void bad(const char *what, const char *ours, const char *theirs)
{
    if (++g_bad > 40)
        return;
    char b[2200];
    wsprintfA(b, "  FAILED %s\n    ours   [%.900s]\n    user32 [%.900s]\n", what, ours, theirs);
    say(b);
}

static char g_ours[1100], g_theirs[1100];
/* one format with up to two 32-bit arguments */
static void fmt2(const char *f, uintptr_t a, uintptr_t b)
{
    g_count++;
    int n1 = str_printf(g_ours, f, a, b);
    int n2 = wsprintfA(g_theirs, f, a, b);
    if (n1 != n2 || lstrcmpA(g_ours, g_theirs)) {
        char w[200];
        wsprintfA(w, "\"%s\" %x %x (%d, %d)", f, a, b, n1, n2);
        bad(w, g_ours, g_theirs);
    }
}

static void formats(void)
{
    static const char *flags[] = {"", "-", "#", "0", "-#", "#0", "-0", "-#0"};
    static const char *widths[] = {"", "1", "5", "12"};
    static const char *precs[] = {"", ".", ".0", ".1", ".3", ".10"};
    static const char *mods[] = {"", "l", "h", "w", "I", "I32"};
    static const char types[] = "diuxXpcsCS";
    static const uint32_t nums[] = {0, 1, 9, 10, 255, 0xffff, 123456, 0x7fffffff, 0x80000000, 0xffffffff, (uint32_t)-42};
    static const char *strs[] = {"", "a", "abc", "hello world, a longer one", NULL};
    static const WCHAR wide[] = {'w', 'i', 'd', 'e', 0};
    char f[40];
    for (int fl = 0; fl < 8; fl++)
        for (int wi = 0; wi < 4; wi++)
            for (int pr = 0; pr < 6; pr++)
                for (int mo = 0; mo < 6; mo++)
                    for (int ty = 0; types[ty]; ty++) {
                        char t = types[ty];
                        /* Wine's user32 counts the 0x of '#' for decimals too without writing it, and so
                         * copies the number's 0 and a stale byte; Windows doesn't. Ours ignores it */
                        if ((fl == 2 || fl == 4 || fl == 5 || fl == 7) && t != 'x' && t != 'X' && t != 'p')
                            continue;
                        wsprintfA(f, "<%%%s%s%s%s%c>", flags[fl], widths[wi], precs[pr], mods[mo], t);
                        if (t == 's' || t == 'S') {
                            int w = (t == 's') ? (mo == 1 || mo == 3) : (mo != 2 && mo != 3);
                            if (w)
                                fmt2(f, (uintptr_t)wide, 0), fmt2(f, 0, 0);
                            else
                                for (int i = 0; i < 5; i++)
                                    fmt2(f, (uintptr_t)strs[i], 0);
                        } else if (t == 'c' || t == 'C') {
                            fmt2(f, 'A', 0);
                            fmt2(f, 'z', 0);
                        } else {
                            for (int i = 0; i < 11; i++)
                                fmt2(f, nums[i], 0);
                        }
                    }
    /* 64-bit numbers take two slots */
    static const char *f64[] = {"%I64d", "%I64u", "%I64x", "%#I64X", "%020I64d", "%-8I64i|"};
    for (int i = 0; i < 6; i++) {
        fmt2(f64[i], 1, 0);
        fmt2(f64[i], 0xffffffff, 0xffffffff);
        fmt2(f64[i], 0x89abcdef, 0x01234567);
        fmt2(f64[i], 0, 0x80000000);
    }
    /* odd ones: unknown types, a trailing %, %%, the mixture the game uses */
    static const char *odd[] = {"%", "a%", "%%", "%%%d", "%y", "%5y|", "%-5y|", "%05y|", "%.3y", "%l", "%h%d",
                                "%I", "%I6d", "%I3d", "%ld %lu %lx", "%hd %hu", "%hx", "%04i:%03i", "%08x",
                                "%-#012x|", "%#x %#X", "%#5x", "%#.5x", "%.0d|", "%.0x|",
                                "%-012d|", "%0-12d|", "%0#x", "%+d", "% d", "%*d", "%.*d", "%q%d", "%%s"};
    for (int i = 0; i < (int)(sizeof odd / sizeof *odd); i++) {
        fmt2(odd[i], 5, 7);
        fmt2(odd[i], (uint32_t)-5, 0);
    }
    fmt2("x%sy%dz", (uintptr_t)"S", 5);
    fmt2("%s %d", (uintptr_t)"", (uint32_t)-5);
    /* longer than the 1024 characters */
    static char big[1500], fb[40];
    for (int i = 0; i < 1499; i++)
        big[i] = (char)('a' + i % 26);
    fmt2("%s", (uintptr_t)big, 0);
    fmt2("12345%s", (uintptr_t)big, 0);
    for (int w = 1015; w < 1030; w++) {
        wsprintfA(fb, "%%%dd|%%s", w);
        fmt2(fb, 77, (uintptr_t)"tail");
        wsprintfA(fb, "%%-%dd|%%s", w);
        fmt2(fb, 77, (uintptr_t)"tail");
        wsprintfA(fb, "%%0%dx|", w);
        fmt2(fb, 0xabc, 0);
        wsprintfA(fb, "%%#0%dx|", w);
        fmt2(fb, 0xabc, 0);
        wsprintfA(fb, "%%.%dd|", w);
        fmt2(fb, -3, 0);
    }
    for (int pre = 1015; pre < 1026; pre++) {
        big[pre] = 0;
        fmt2("%s%d", (uintptr_t)big, 123456);
        fmt2("%s%#x", (uintptr_t)big, 0x1234);
        fmt2("%s%c%c", (uintptr_t)big, 'X');
        fmt2("%s%%%%", (uintptr_t)big, 0);
        fmt2("%s%5s", (uintptr_t)big, (uintptr_t)"ab");
        big[pre] = 'q';
    }
}

static void strings(void)
{
    char a[64], b[64];
    static const char *src[] = {"", "x", "hello", "a longer string of text"};
    for (int i = 0; i < 4; i++)
        for (int n = -1; n < 30; n++) {
            g_count++;
            lstrcpyA(a, "################################");
            lstrcpyA(b, "################################");
            char *r1 = str_copyn(a, src[i], n), *r2 = lstrcpynA(b, src[i], n);
            if ((r1 == a) != (r2 == b) || memcmp(a, b, sizeof a))
                bad("lstrcpynA", a, b);
        }
    g_count++;
    if (str_len(NULL) != lstrlenA(NULL) || str_len("abc") != 3)
        bad("lstrlenA", "", "");
    lstrcpyA(a, "abc");
    str_cat(a, "def");
    lstrcpyA(b, "abc");
    lstrcatA(b, "def");
    g_count++;
    if (lstrcmpA(a, b))
        bad("lstrcatA", a, b);
}

/* the platform layer's comparisons give user32's results (on Windows they are its calls;
 * this holds the reference results for the POSIX implementation) */
static void compares(void)
{
    static const char *s[] = {"", "a", "A", "b", "B", "ab", "aB", "Ab", "a-b", "ab-", "-ab", "a'b", "co-op", "coop",
                              "1", "10", "9", "a1", "a 1", "a_1", "_a", "~", "!", "Z", "z", "\xe4", "\xc4", "ae",
                              "ss", "\xdf", "menu", "MENU", "Menu1", "menu2", "scene", "SCENE_A"};
    int n = sizeof s / sizeof *s;
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) {
            g_count += 2;
            int c1 = plat_text_compare(s[i], s[j], 0), c2 = lstrcmpA(s[i], s[j]);
            int i1 = plat_text_compare(s[i], s[j], 1), i2 = lstrcmpiA(s[i], s[j]);
            if (c1 != c2 || i1 != i2) {
                char w[100], o[40], t[40];
                wsprintfA(w, "compare \"%s\" \"%s\"", s[i], s[j]);
                wsprintfA(o, "%d %d", c1, i1);
                wsprintfA(t, "%d %d", c2, i2);
                bad(w, o, t);
            }
        }
    for (int c = 1; c < 256; c++) {
        g_count++;
        if ((uint8_t)plat_char_lower(c) != (uint8_t)(uintptr_t)CharLowerA((LPSTR)(uintptr_t)c))
            bad("CharLowerA", "", "");
    }
}

/* src/platform/textsort.c, renamed for this test */
int our_text_compare(const char *a, const char *b, int ignore_case);
int our_char_lower(int c);

static uint32_t g_seed = 1;
static uint32_t rnd(void) { return g_seed = g_seed * 1103515245u + 12345u, g_seed >> 8; }

static void compare_ours(const char *a, const char *b)
{
    g_count += 2;
    int c1 = our_text_compare(a, b, 0), c2 = lstrcmpA(a, b);
    int i1 = our_text_compare(a, b, 1), i2 = lstrcmpiA(a, b);
    if (c1 != c2 || i1 != i2) {
        char w[160], o[40], t[40], ha[40] = "", hb[40] = "";
        for (const unsigned char *p = (const unsigned char *)a; *p && p < (const unsigned char *)a + 8; p++)
            wsprintfA(ha + lstrlenA(ha), "%02x", *p);
        for (const unsigned char *p = (const unsigned char *)b; *p && p < (const unsigned char *)b + 8; p++)
            wsprintfA(hb + lstrlenA(hb), "%02x", *p);
        wsprintfA(w, "textsort [%s] [%s]", ha, hb);
        wsprintfA(o, "%d %d", c1, i1);
        wsprintfA(t, "%d %d", c2, i2);
        bad(w, o, t);
    }
}

/* our own comparison (the POSIX layer's) against user32 */
static void compares_ours(void)
{
    char a[8], b[8];
    for (int x = 1; x < 256; x++) /* every pair of single characters */
        for (int y = 1; y < 256; y++) {
            a[0] = (char)x, a[1] = 0, b[0] = (char)y, b[1] = 0;
            compare_ours(a, b);
        }
    static const char abc[] = "aAbBzZ09 _-'.!~\xe4\xc4\xe6\xc6\xdf\x8a\x9a\xad\x01\x7f\xaa\xb2";
    int n = sizeof abc - 1;
    for (int i = 0; i < n * n; i++) /* every pair of two-character strings from abc */
        for (int j = 0; j < n * n; j++) {
            a[0] = abc[i / n], a[1] = abc[i % n], a[2] = 0;
            b[0] = abc[j / n], b[1] = abc[j % n], b[2] = 0;
            compare_ours(a, b);
        }
    for (int k = 0; k < 300000; k++) { /* random ones from abc, and from everything */
        int la = 1 + (int)(rnd() % 6), lb = 1 + (int)(rnd() % 6), all = k & 1;
        for (int i = 0; i < la; i++)
            a[i] = all ? (char)(1 + rnd() % 255) : abc[rnd() % (uint32_t)n];
        for (int i = 0; i < lb; i++)
            b[i] = all ? (char)(1 + rnd() % 255) : abc[rnd() % (uint32_t)n];
        a[la] = b[lb] = 0;
        if (k % 3 == 0) /* often equal but for one character */
            for (int i = 0; i < 7; i++)
                b[i] = a[i];
        if (k % 3 == 0)
            b[rnd() % (uint32_t)la] = abc[rnd() % (uint32_t)n];
        compare_ours(a, b);
    }
    for (int c = 1; c < 256; c++) {
        g_count++;
        if ((uint8_t)our_char_lower(c) != (uint8_t)(uintptr_t)CharLowerA((LPSTR)(uintptr_t)c))
            bad("our CharLowerA", "", "");
    }
}

static void rects(void)
{
    static const int v[] = {-5, 0, 3, 10};
    RECT a, b, o1, o2;
    for (int i = 0; i < 256; i++)
        for (int j = 0; j < 256; j += 7) {
            SetRect(&a, v[i & 3], v[i >> 2 & 3], v[i >> 4 & 3], v[i >> 6 & 3]);
            SetRect(&b, v[j & 3], v[j >> 2 & 3], v[j >> 4 & 3], v[j >> 6 & 3]);
            g_count += 4;
            memset(&o1, 0x55, sizeof o1), memset(&o2, 0x55, sizeof o2);
            if (rc_intersect(&o1, &a, &b) != IntersectRect(&o2, &a, &b) || memcmp(&o1, &o2, sizeof o1))
                bad("IntersectRect", "", "");
            memset(&o1, 0x55, sizeof o1), memset(&o2, 0x55, sizeof o2);
            if (rc_union(&o1, &a, &b) != UnionRect(&o2, &a, &b) || memcmp(&o1, &o2, sizeof o1))
                bad("UnionRect", "", "");
            if (rc_contains(&a, v[j & 3], v[j >> 2 & 3]) != PtInRect(&a, (POINT){v[j & 3], v[j >> 2 & 3]}))
                bad("PtInRect", "", "");
            if (rc_empty(&a) != IsRectEmpty(&a))
                bad("IsRectEmpty", "", "");
        }
    o1 = a, o2 = a;
    rc_offset(&o1, 3, -4), OffsetRect(&o2, 3, -4);
    rc_inflate(&o1, -2, 6), InflateRect(&o2, -2, 6);
    g_count++;
    if (memcmp(&o1, &o2, sizeof o1))
        bad("OffsetRect/InflateRect", "", "");
}

void __stdcall check_entry(void)
{
    formats();
    strings();
    compares();
    compares_ours();
    rects();
    char b[100];
    wsprintfA(b, "%d checks, %d failed\n", g_count, g_bad);
    say(b);
    ExitProcess(g_bad != 0);
}
