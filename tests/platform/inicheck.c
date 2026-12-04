/* inicheck.exe: our .ini functions (src/platform/ini.c, built in as our_ini_*) against
 * Windows' GetPrivateProfileStringA, GetPrivateProfileIntA and WritePrivateProfileStringA:
 * the results and buffers of reads with every buffer size, and the files after writes.
 * Run under Wine; its files are made in the current folder and removed. */
#include <windows.h>
#include "platform.h"

uint32_t our_ini_int(const char *section, const char *key, int32_t def, const char *file);
uint32_t our_ini_string(const char *section, const char *key, const char *def, char *buf, uint32_t n, const char *file);
int our_ini_write(const char *section, const char *key, const char *value, const char *file);

static int g_bad, g_count;
static void say(const char *s)
{
    DWORD done;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s, (DWORD)lstrlenA(s), &done, NULL);
    HANDLE f = CreateFileA("inicheck.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        WriteFile(f, s, (DWORD)lstrlenA(s), &done, NULL);
        CloseHandle(f);
    }
}

/* text with its control characters visible */
static void show(char *out, const char *s, int n)
{
    int at = 0;
    for (int i = 0; i < n && at < 160; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 32 || c >= 127)
            at += wsprintfA(out + at, "\\x%02x", c);
        else
            out[at++] = (char)c;
    }
    out[at] = 0;
}

static void bad(const char *what, const char *ours, int n1, const char *theirs, int n2)
{
    if (++g_bad > 3000)
        return;
    char a[2500], b[2500], line[6000];
    show(a, ours, n1);
    show(b, theirs, n2);
    wsprintfA(line, "  FAILED %s\n    ours    [%s]\n    windows [%s]\n", what, a, b);
    say(line);
}

static void put_file(const char *name, const char *text)
{
    HANDLE f = CreateFileA(name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD done;
    WriteFile(f, text, (DWORD)lstrlenA(text), &done, NULL);
    CloseHandle(f);
}

static int get_file(const char *name, char *buf, int n)
{
    HANDLE f = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD done = 0;
    if (f == INVALID_HANDLE_VALUE)
        return -1;
    ReadFile(f, buf, (DWORD)n, &done, NULL);
    CloseHandle(f);
    return (int)done;
}

static const char g_text[] =
    "orphan=1\r\n"
    "[Dominion]\r\n"
    "GraphicsQuality=2          ; valid settings: 1, 2 or 3\r\n"
    "VideoMode = 640\r\n"
    "  Spaced Key  =   spaced value   \r\n"
    "Quoted=\"in quotes\"\r\n"
    "Single='single'\r\n"
    "Half=\"open\r\n"
    "Empty=\r\n"
    "NoEquals\r\n"
    ";Comment=1\r\n"
    "  ; indented comment\r\n"
    "MainDir=.\\\\\r\n"
    "Tab\t=\tvalue\t\r\n"
    "Dup=first\r\n"
    "Dup=second\r\n"
    "Hex=0x1F\r\n"
    "Neg=-25\r\n"
    "Plus=+7\r\n"
    "Oct=0o17\r\n"
    "Bin=0b101\r\n"
    "Big=4294967296\r\n"
    "Huge=99999999999\r\n"
    "Word=abc\r\n"
    "Lead=   42abc\r\n"
    "Exp=1e3\r\n"
    "\r\n"
    "[ Spaced Section ]\r\n"
    "a=1\r\n"
    "[Unclosed\r\n"
    "b=2\r\n"
    "[dominion]\r\n"
    "Later=x\r\n"
    "VideoMode=800\r\n"
    "[Empty Section]\r\n"
    "\r\n"
    "[LF]\n"
    "lf=yes\n"
    "[Last]\r\n"
    "nolinebreak=end";

static void read_one(const char *file, const char *section, const char *key, const char *def)
{
    static const uint32_t sizes[] = {1, 2, 3, 4, 5, 8, 13, 64, 1024};
    for (int i = 0; i < 9; i++) {
        char b1[1100], b2[1100], what[200];
        memset(b1, 0x55, sizeof b1);
        memset(b2, 0x55, sizeof b2);
        uint32_t n1 = our_ini_string(section, key, def, b1, sizes[i], file);
        uint32_t n2 = GetPrivateProfileStringA(section, key, def, b2, sizes[i], file);
        int show_n = (int)(sizes[i] < 1100 ? sizes[i] : 1100);
        g_count++;
        if (n1 != n2 || memcmp(b1, b2, (size_t)show_n)) {
            wsprintfA(what, "read [%s] [%s] def [%s] size %u: %u, %u", section ? section : "(null)", key ? key : "(null)",
                      def ? def : "(null)", sizes[i], n1, n2);
            bad(what, b1, show_n, b2, show_n);
        }
    }
    g_count++;
    uint32_t i1 = our_ini_int(section, key, -3, file), i2 = GetPrivateProfileIntA(section, key, -3, file);
    if (key && i1 != i2) {
        char what[200], o[20], t[20];
        wsprintfA(what, "int [%s] [%s]", section ? section : "(null)", key);
        wsprintfA(o, "%u", i1);
        wsprintfA(t, "%u", i2);
        bad(what, o, lstrlenA(o), t, lstrlenA(t));
    }
}

static void reads(void)
{
    static const char *keys[] = {"GraphicsQuality", "videomode", "Spaced Key", "Quoted", "Single", "Half", "Empty",
                                 "NoEquals", ";Comment", "Comment", "MainDir", "Tab", "Dup", "Hex", "Neg", "Plus", "Oct",
                                 "Bin", "Big", "Huge", "Word", "Lead", "Exp", "Later", "missing", "orphan", NULL};
    static const char *sections[] = {"Dominion", "DOMINION", "Spaced Section", " Spaced Section ", "Unclosed",
                                     "Empty Section", "LF", "Last", "Nowhere", NULL};
    static const char *defs[] = {"default", "  trailing  ", "", NULL};
    put_file(".\\inicheck_r.ini", g_text);
    for (int s = 0; s < 10; s++)
        for (int k = 0; k < 27; k++)
            for (int d = 0; d < 4; d++)
                read_one(".\\inicheck_r.ini", sections[s], keys[k], defs[d]);
    read_one(".\\inicheck_r.ini", "Spaced Section", "a", "x");
    read_one(".\\inicheck_r.ini", "Unclosed", "b", "x");
    read_one(".\\inicheck_r.ini", "LF", "lf", "x");
    read_one(".\\inicheck_r.ini", "Last", "nolinebreak", "x");
    read_one(".\\inicheck_none.ini", "Dominion", "VideoMode", "none");
    read_one(".\\inicheck_none.ini", NULL, NULL, "none");
    DeleteFileA(".\\inicheck_r.ini");
}

/* what an .ini file says, as Windows reads it: its sections, each one's keys and values */
static int meaning(const char *file, char *out, int n)
{
    static char sections[4096], keys[4096], value[1024];
    int at = 0;
    GetPrivateProfileStringA(NULL, NULL, "", sections, sizeof sections, file);
    for (char *s = sections; *s; s += lstrlenA(s) + 1) {
        GetPrivateProfileStringA(s, NULL, "", keys, sizeof keys, file);
        at += wsprintfA(out + at, "[%s]", s);
        for (char *k = keys; *k && at < n - 2200; k += lstrlenA(k) + 1) {
            GetPrivateProfileStringA(s, k, "", value, sizeof value, file);
            at += wsprintfA(out + at, "%s=%s;", k, value);
        }
    }
    return at;
}

/* a series of writes applied to both copies, by ours and by Windows: the results, and what
 * the files say afterwards (Windows' reader on both; Wine rewrites a whole file in its own
 * form, real Windows changes only the line, as ours does) */
static void writes(void)
{
    static const char *const ops[][3] = {
        {"Dominion", "VideoMode", "1024"},      /* a key replaced (its first one) */
        {"Dominion", "Spaced Key", "new"},      /* a key with blanks around its name */
        {"Dominion", "Brand New", "value"},     /* a new key */
        {"dominion", "Later", "y"},             /* the second section of the same name */
        {"Empty Section", "k", "v"},            /* a key in an empty section */
        {"LF", "lf2", "added"},                 /* in a section with LF line breaks */
        {"Last", "after", "end"},               /* after a line without a line break */
        {"New Section", "first", "1"},          /* a new section */
        {"New Section", "second", "2"},
        {"Dominion", "Dup", NULL},              /* a key deleted */
        {"Dominion", "missing", NULL},          /* a missing key deleted */
        {"Spaced Section", NULL, NULL},         /* a section deleted */
        {"Nowhere", NULL, NULL},                /* a missing section deleted */
        {"Dominion", "Quoted", "\"q\""},        /* a quoted value written */
        {"Dominion", "Empty", ""},              /* an empty value */
        {"Dominion", "", "blank key"},          /* an empty key name */
    };
    int n = sizeof ops / sizeof *ops;
    put_file(".\\inicheck_a.ini", g_text);
    put_file(".\\inicheck_b.ini", g_text);
    for (int i = 0; i < n; i++) {
        int r1 = our_ini_write(ops[i][0], ops[i][1], ops[i][2], ".\\inicheck_a.ini");
        int r2 = WritePrivateProfileStringA(ops[i][0], ops[i][1], ops[i][2], ".\\inicheck_b.ini") != 0;
        WritePrivateProfileStringA(NULL, NULL, NULL, ".\\inicheck_b.ini"); /* (flush Windows' cache) */
        static char f1[16384], f2[16384];
        int n1 = meaning(".\\inicheck_a.ini", f1, sizeof f1), n2 = meaning(".\\inicheck_b.ini", f2, sizeof f2);
        g_count++;
        if (r1 != r2 || n1 != n2 || memcmp(f1, f2, (size_t)n1)) {
            char what[200];
            wsprintfA(what, "write [%s] [%s] [%s]: %d, %d", ops[i][0], ops[i][1] ? ops[i][1] : "(null)",
                      ops[i][2] ? ops[i][2] : "(null)", r1, r2);
            bad(what, f1, n1 > 0 ? n1 : 0, f2, n2 > 0 ? n2 : 0);
            CopyFileA(".\\inicheck_b.ini", ".\\inicheck_a.ini", FALSE); /* (go on from the same state) */
        }
    }
    /* a new file */
    DeleteFileA(".\\inicheck_a.ini");
    DeleteFileA(".\\inicheck_b.ini");
    our_ini_write("S", "k", "v", ".\\inicheck_a.ini");
    WritePrivateProfileStringA("S", "k", "v", ".\\inicheck_b.ini");
    WritePrivateProfileStringA(NULL, NULL, NULL, ".\\inicheck_b.ini");
    static char f1[256], f2[256]; /* (a new file: the same bytes) */
    int n1 = get_file(".\\inicheck_a.ini", f1, sizeof f1), n2 = get_file(".\\inicheck_b.ini", f2, sizeof f2);
    g_count++;
    if (n1 != n2 || memcmp(f1, f2, (size_t)(n1 > 0 ? n1 : 0)))
        bad("write to a new file", f1, n1 > 0 ? n1 : 0, f2, n2 > 0 ? n2 : 0);
    DeleteFileA(".\\inicheck_a.ini");
    DeleteFileA(".\\inicheck_b.ini");
}

void __stdcall check_entry(void)
{
    reads();
    writes();
    char b[100];
    wsprintfA(b, "%d checks, %d failed\n", g_count, g_bad);
    say(b);
    ExitProcess(g_bad != 0);
}
