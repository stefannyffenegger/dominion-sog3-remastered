/* Ours (Phase 2): rebindable keys. Dominion.ini's [Keys] section has lines
 * `YourKey=GameKey`: pressing YourKey does what GameKey does in the original, e.g.
 * `F9=Num+` (faster), `Q=Ctrl+1` (make group 1) or `W=Up`; `Key=None` makes a key do
 * nothing. Keys not listed do what they always did, so moving an action takes two lines
 * (`F9=Num+` and `Num+=None`). Modifiers are written before the key (Shift+, Ctrl+, Alt+)
 * and must match: `W=Up` leaves Shift+W as it was. The game's window handler translates
 * each key message (wndproc.c), the modifiers given to the game too; keys the game polls
 * (scrolling: the arrows, Home, End, PageUp, PageDown) count as held while a key that does
 * what they do is. Not while text is typed (the chat line). */
#include "iso_core.h"
#include "keys.h"
#include "platform.h"

#define MAX_BINDS 160

typedef struct {
    uint8_t smods, svk, dmods, dvk, drop;
} Bind;

static Bind g_binds[MAX_BINDS];
static int g_n, g_loaded;
static uint16_t g_up[256]; /* per key held: what its press became (0x100 | vk | mods << 9; 0x8000 dropped) */

static const struct {
    const char *name;
    uint8_t vk;
} g_names[] = {
    {"Backspace", 0x08}, {"Tab", 0x09}, {"Return", 0x0d}, {"Enter", 0x0d}, {"Pause", 0x13}, {"CapsLock", 0x14},
    {"Escape", 0x1b}, {"Esc", 0x1b}, {"Space", 0x20}, {"PageUp", 0x21}, {"PageDown", 0x22}, {"End", 0x23},
    {"Home", 0x24}, {"Left", 0x25}, {"Up", 0x26}, {"Right", 0x27}, {"Down", 0x28}, {"PrintScreen", 0x2c},
    {"Insert", 0x2d}, {"Delete", 0x2e}, {"Num*", 0x6a}, {"Num+", 0x6b}, {"Num-", 0x6d}, {"Num.", 0x6e},
    {"Num/", 0x6f}, {"ScrollLock", 0x91}, {"Semicolon", 0xba}, {"Equals", 0xbb}, {"Plus", 0xbb},
    {"Comma", 0xbc}, {"Minus", 0xbd}, {"Period", 0xbe}, {"Slash", 0xbf}, {"Grave", 0xc0},
    {"LeftBracket", 0xdb}, {"Backslash", 0xdc}, {"RightBracket", 0xdd}, {"Quote", 0xde},
};

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

/* `s` (len n) is `name`, case ignored */
static int same(const char *s, int n, const char *name)
{
    int i = 0;
    for (; i < n && name[i]; i++)
        if (lower((uint8_t)s[i]) != lower((uint8_t)name[i]))
            return 0;
    return i == n && !name[i];
}

/* a key with its modifiers ("Ctrl+Shift+F2", "Num+", "None"): 1 and the key, 2 for None,
 * 0 if not a key */
static int parse(const char *s, uint8_t *mods, uint8_t *vk)
{
    static const struct {
        const char *name;
        uint8_t mod;
    } prefix[] = {{"shift+", KEYS_SHIFT}, {"ctrl+", KEYS_CTRL}, {"alt+", KEYS_ALT}};
    while (*s == ' ' || *s == '\t')
        s++;
    int n = 0;
    while (s[n] && s[n] != ';' && s[n] != ' ' && s[n] != '\t')
        n++;
    *mods = 0;
    for (int again = 1; again;) {
        again = 0;
        for (unsigned k = 0; k < sizeof prefix / sizeof *prefix; k++) {
            int len = 0;
            while (prefix[k].name[len])
                len++;
            if (n > len && same(s, len, prefix[k].name)) {
                *mods |= prefix[k].mod;
                s += len;
                n -= len;
                again = 1;
            }
        }
    }
    if (!n || same(s, n, "none"))
        return *mods ? 0 : 2;
    if (n == 1 && ((s[0] >= '0' && s[0] <= '9') || (lower((uint8_t)s[0]) >= 'a' && lower((uint8_t)s[0]) <= 'z'))) {
        *vk = (uint8_t)(s[0] >= 'a' ? s[0] - 32 : s[0]);
        return 1;
    }
    if ((n == 2 || n == 3) && lower((uint8_t)s[0]) == 'f' && s[1] >= '1' && s[1] <= '9') {
        int f = s[1] - '0';
        if (n == 3) {
            if (s[2] < '0' || s[2] > '9')
                return 0;
            f = f * 10 + s[2] - '0';
        }
        if (f > 12)
            return 0;
        *vk = (uint8_t)(0x6f + f);
        return 1;
    }
    if (n == 4 && same(s, 3, "num") && s[3] >= '0' && s[3] <= '9') {
        *vk = (uint8_t)(0x60 + s[3] - '0');
        return 1;
    }
    for (unsigned k = 0; k < sizeof g_names / sizeof *g_names; k++)
        if (same(s, n, g_names[k].name)) {
            *vk = g_names[k].vk;
            return 1;
        }
    return 0;
}

static void load(void)
{
    static char names[8192];
    char value[96];
    g_loaded = 1;
    uint32_t len = plat_ini_string("Keys", NULL, "", names, sizeof names, "Dominion.ini");
    for (uint32_t at = 0; at < len && names[at] && g_n < MAX_BINDS;) {
        const char *name = names + at;
        uint32_t n = 0;
        while (name[n])
            n++;
        at += n + 1;
        Bind b = {0};
        uint8_t m, k = 0;
        if (parse(name, &m, &k) != 1 || k == 0x10 || k == 0x11 || k == 0x12)
            continue;
        b.smods = m;
        b.svk = k;
        plat_ini_string("Keys", name, "", value, sizeof value, "Dominion.ini");
        int r = parse(value, &m, &k);
        if (!r)
            continue;
        b.drop = r == 2;
        b.dmods = b.drop ? 0 : m;
        b.dvk = b.drop ? 0 : k;
        g_binds[g_n++] = b;
    }
}

static const Bind *find(uint32_t mods, uint32_t vk)
{
    for (int i = 0; i < g_n; i++)
        if (g_binds[i].svk == vk && g_binds[i].smods == mods)
            return &g_binds[i];
    return NULL;
}

int keys_translate(int down, uint32_t mods, uint32_t *vk, uint32_t *out_mods)
{
    if (!g_loaded)
        load();
    if (*vk > 0xff || !g_n)
        return 0;
    if (!down) {
        uint16_t r = g_up[*vk];
        g_up[*vk] = 0;
        if (r & 0x8000)
            return -1;
        if (!r)
            return 0;
        *vk = r & 0xff;
        *out_mods = r >> 9 & 7;
        return 1;
    }
    const Bind *b = find(mods, *vk);
    if (!b) {
        g_up[*vk] = 0;
        return 0;
    }
    if (b->drop) {
        g_up[*vk] = 0x8000;
        return -1;
    }
    g_up[*vk] = (uint16_t)(0x100 | b->dvk | b->dmods << 9);
    *vk = b->dvk;
    *out_mods = b->dmods;
    return 1;
}

static int held(uint32_t vk) { return (plat_key_now((int)vk) & 0x8000) != 0; }

int keys_held(uint32_t vk)
{
    if (!g_loaded)
        load();
    if (!g_n)
        return held(vk);
    if (held(vk) && !find(0, vk))
        return 1;
    for (int i = 0; i < g_n; i++)
        if (!g_binds[i].drop && g_binds[i].dvk == vk && !g_binds[i].dmods && held(g_binds[i].svk))
            return 1;
    return 0;
}
