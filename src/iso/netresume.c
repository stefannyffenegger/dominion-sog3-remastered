/* Ours (Phase 2): a network game resumed from a saved game.
 *
 * A network game's save has one more chunk (NET_CHUNK, right after the header): the
 * computer players' planners. In the lobby the host's map list shows the network saves
 * after the maps, each as its map (so the players check that map as usual) with the
 * save's name as its title. When the host starts the match with a save chosen, it sends
 * the save, packed, to the others in pieces, then the start positions with the unit count
 * RESUME_MARK. Instead of the start kits every machine then loads the save and takes back
 * its own player: the one of its slot in the lobby, with that slot's name and network
 * flags; the host's computer players go on where they were. */
#include "iso_core.h"
#include "netresume.h"
#include "savegame.h"
#include "skirmish.h"
#include "mappath.h"
#include "netstart.h"
#include "objects.h"
#include "crt.h"
#include "imports.h"
#include "platform.h"
#include "strfmt.h"
#include "misc.h"

#define NET_SESSION I(uint32_t, 0x1816)
#define IS_HOST I(int32_t, 0x148)
#define IS_NET I(int32_t, 0x175)
#define ISO_FILES 0x18f0
#define ISO_FILE_COUNT 0x179f
#define NAME(i) ((char *)IP(uint8_t *, ISO_FILES) + (i) * 0x104)

#define NET_CHUNK 1000
#define NET_MAGIC 0x5354454e /* "NETS" */
#define TEMP_NAME "netresume.tmp"
#define PAK_NAME "netresume.pak"
#define PAK_MAGIC 0x4b50524e /* "NRPK" */
#define send_file ((int(__cdecl *)(uint32_t, uint32_t, const char *))imp_DPSendFileTo)
/* the network flags (+0x2fc7) that belong to the session, not to the saved game: in the
 * match, ready, away */
#define SESSION_FLAGS (0x200 | 0x40 | 0x4)
#define NAME_SIZE 0x32 /* +0x1b6d up to the side (+0x1b9f) */

struct Save {
    char path[0x104];
    char title[0x40];
    char map[0x104];
};
static struct Save *g_saves;
static int32_t g_save_count, g_first = -1, g_chosen = -1;
static uint8_t *g_plan;      /* the planners from the save being loaded */
static uint32_t g_plan_size;
static int g_restore;        /* loading a network save: the session's players are kept */
static uint32_t g_local, g_kind[8], g_count[2]; /* +0x1b1b, +0x1b17: the session's player and ready counts */
static uint16_t g_flags[8];
static uint8_t g_saved_ai; /* the players that were computer players in the save */
static char g_names[8][NAME_SIZE];

static void save_dir(char *out, uint32_t n)
{
    plat_ini_string("Dominion", "LoadSaveDir", ".\\", out, n, "Dominion.ini");
    path_unescape(out);
}

/* ---- the save's chunk ---- */

int32_t __cdecl netsave_write(void)
{
    if (!IS_NET)
        return 1;
    uint32_t n = skirmish_state_size(), size = 16 + n;
    uint8_t *c = winmalloc(size, 1);
    if (!c)
        return 0;
    P(int32_t, c, 0) = NET_CHUNK;
    P(int32_t, c, 4) = (int32_t)size;
    P(uint32_t, c, 8) = NET_MAGIC;
    P(uint32_t, c, 12) = n;
    skirmish_state_get(c + 16);
    int32_t r = save_chunk_write((const int32_t *)c);
    winfree(c);
    return r;
}

int32_t __cdecl netsave_read(const uint8_t *c)
{
    if (P(uint32_t, c, 8) != NET_MAGIC)
        return 1;
    uint32_t n = P(uint32_t, c, 12);
    if (g_plan)
        winfree(g_plan);
    g_plan = NULL;
    g_plan_size = 0;
    if (n == skirmish_state_size() && (g_plan = winmalloc(n, 1))) {
        memcpy(g_plan, c + 16, n);
        g_plan_size = n;
    }
    return 1;
}

/* after the state chunk: this machine's player and the session's flags and names again */
void __cdecl netsave_after_state(void)
{
    if (!g_restore)
        return;
    I(uint32_t, 0x1b65) = g_local;
    I(uint32_t, 0x1b1b) = g_count[0];
    I(uint32_t, 0x1b17) = g_count[1];
    for (int p = 0; p < 8; p++) {
        uint16_t *f = &I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7);
        *f = (uint16_t)((*f & ~SESSION_FLAGS) | (g_flags[p] & SESSION_FLAGS));
        if (I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b69) == 2)
            g_saved_ai |= (uint8_t)(1u << p);
        I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b69) = g_kind[p];
        if (g_flags[p] & 0x200)
            memcpy(g_iso + p * ISO_PLAYER_SIZE + 0x1b6d, g_names[p], NAME_SIZE);
    }
}

/* ---- the host's lobby list ---- */

/* the map a network save is of, into `map` (0x104): 0 when it is not one */
static int save_map(const char *path, char *map)
{
    uint8_t h[24];
    PlatMmio f = plat_mmio_open((char *)path, 0);
    if (!f)
        return 0;
    int ok = plat_mmio_read(f, (HPSTR)h, 24) == 24 && P(int32_t, h, 0) == 10 && P(int32_t, h, 12) == NET_CHUNK &&
             P(uint32_t, h, 20) == NET_MAGIC;
    if (ok) {
        int32_t c[0x43];
        plat_mmio_seek(f, 12 + P(int32_t, h, 16), PLAT_SEEK_SET);
        ok = plat_mmio_read(f, (HPSTR)c, sizeof c) == (LONG)sizeof c && c[0] == 0x1e;
        if (ok) {
            memcpy(map, c + 2, 0x103);
            map[0x103] = 0;
        }
    }
    plat_mmio_close(f);
    return ok;
}

void __cdecl netresume_list(void)
{
    char dir[0x104], pattern[0x110], map[0x104], path[0x200];
    PlatFindData fd;
    g_first = -1;
    g_chosen = -1;
    g_save_count = 0;
    if (!IS_HOST || !IS_NET || !IP(void *, ISO_FILES))
        return;
    save_dir(dir, sizeof dir);
    str_printf(pattern, "%s*.WSP", dir);
    PlatFind find = plat_find_first(pattern, &fd);
    if (!find)
        return;
    int32_t maps = I(int32_t, ISO_FILE_COUNT), n = 0, room = 0;
    struct Save *saves = NULL;
    char (*names)[0x104] = NULL;
    do {
        str_printf(path, "%s%s", dir, fd.name);
        if (!save_map(path, map))
            continue;
        /* only saves of a map in the list */
        int known = 0;
        for (int32_t i = 0; i < maps && !known; i++)
            known = !crt_strcmpi(NAME(i), map);
        if (!known)
            continue;
        if (n == room) {
            room = room ? room * 2 : 8;
            struct Save *s = winmalloc((SIZE_T)room * sizeof *s, 1);
            char(*m)[0x104] = winmalloc((SIZE_T)room * 0x104, 1);
            if (!s || !m)
                break;
            if (n) {
                memcpy(s, saves, (size_t)n * sizeof *s);
                memcpy(m, names, (size_t)n * 0x104);
                winfree(saves);
                winfree(names);
            }
            saves = s;
            names = m;
        }
        crt_strncpy(saves[n].path, path, sizeof saves[n].path - 1);
        crt_strncpy(saves[n].title, fd.name, sizeof saves[n].title - 1);
        char *dot = NULL;
        for (char *q = saves[n].title; *q; q++)
            if (*q == '.')
                dot = q;
        if (dot)
            *dot = 0;
        crt_strcpy(names[n], map);
        crt_strcpy(saves[n].map, map);
        n++;
    } while (plat_find_next(find, &fd) == 1);
    plat_find_close(find);
    if (!n)
        return;
    uint8_t *list = winmalloc((SIZE_T)(maps + n) * 0x104, 1);
    if (list) {
        memcpy(list, IP(uint8_t *, ISO_FILES), (size_t)maps * 0x104);
        memcpy(list + maps * 0x104, names, (size_t)n * 0x104);
        winfree(IP(void *, ISO_FILES));
        IP_SET(void *, ISO_FILES, list);
        I(int32_t, ISO_FILE_COUNT) = maps + n;
        if (g_saves)
            winfree(g_saves);
        g_saves = saves;
        saves = NULL;
        g_save_count = n;
        g_first = maps;
    }
    if (saves)
        winfree(saves);
    winfree(names);
}

static int save_index(int32_t index)
{
    return g_first >= 0 && index >= g_first && index < g_first + g_save_count ? index - g_first : -1;
}

void __cdecl netresume_title(int32_t index, char *name, char *title)
{
    int s = IS_HOST && IS_NET ? save_index(index) : -1;
    if (s >= 0) {
        str_printf(name, "Saved %s", g_saves[s].title);
        str_printf(title, "Saved %s", g_saves[s].title);
    }
}

/* the host's list shows a save by its name, which the lobby's script then gives as the
 * scenario to load: "Saved <save>" plus an ending becomes the save's map plus that ending */
const char *__cdecl netresume_scenario(const char *file)
{
    static char out[0x200];
    char shown[0x60];
    if (!IS_HOST || !IS_NET || g_chosen < 0)
        return file;
    str_printf(shown, "Saved %s", g_saves[g_chosen].title);
    size_t n = crt_strlen(shown), m = crt_strlen(g_saves[g_chosen].map);
    if (crt_strncmp(file, shown, n) || m < 4 || m - 4 + crt_strlen(file + n) >= sizeof out)
        return file;
    memcpy(out, g_saves[g_chosen].map, m - 4);
    crt_strcpy(out + m - 4, file + n);
    return out;
}

/* PackBits: n < 0x80, n + 1 bytes as they are; n >= 0x80, the next byte n - 0x7d times */
static uint32_t pack(const uint8_t *in, uint32_t n, uint8_t *out)
{
    uint32_t i = 0, o = 0;
    while (i < n) {
        uint32_t run = 1;
        while (i + run < n && run < 130 && in[i + run] == in[i])
            run++;
        if (run >= 3) {
            out[o++] = (uint8_t)(run + 0x7d);
            out[o++] = in[i];
            i += run;
            continue;
        }
        uint32_t start = i, lit = 0;
        while (i < n && lit < 128) {
            if (i + 2 < n && in[i] == in[i + 1] && in[i] == in[i + 2])
                break;
            i++;
            lit++;
        }
        out[o++] = (uint8_t)(lit - 1);
        memcpy(out + o, in + start, lit);
        o += lit;
    }
    return o;
}

static int unpack(const uint8_t *in, uint32_t n, uint8_t *out, uint32_t raw)
{
    uint32_t i = 0, o = 0;
    while (i < n) {
        uint32_t c = in[i++];
        if (c >= 0x80) {
            uint32_t run = c - 0x7d;
            if (i >= n || o + run > raw)
                return 0;
            memset(out + o, in[i++], run);
            o += run;
        } else {
            uint32_t lit = c + 1;
            if (i + lit > n || o + lit > raw)
                return 0;
            memcpy(out + o, in + i, lit);
            i += lit;
            o += lit;
        }
    }
    return o == raw;
}

/* the packed copy the others get: PAK_MAGIC, the save's size, then the packed save */
static void pak_path(char *out)
{
    if (IS_HOST) {
        char dir[0x104];
        save_dir(dir, sizeof dir);
        str_printf(out, "%s%s", dir, PAK_NAME);
    } else {
        map_path(PAK_NAME, out, 1); /* where NETPLAY puts a file it is sent: MapsDir */
    }
}

static int pak_write(const char *save, const char *pak)
{
    PlatFile f = plat_file_open(save, PLAT_READ, PLAT_OPEN_EXISTING);
    if (!f)
        return 0;
    uint32_t raw = plat_file_size(f), got = 0, put = 0;
    uint8_t *data = winmalloc(raw ? raw : 1, 1), *packed = winmalloc(raw + raw / 128 + 16, 1);
    int ok = data && packed && plat_file_read(f, data, raw, &got) && got == raw;
    plat_file_close(f);
    if (ok) {
        P(uint32_t, packed, 0) = PAK_MAGIC;
        P(uint32_t, packed, 4) = raw;
        uint32_t size = 8 + pack(data, raw, packed + 8);
        f = plat_file_open(pak, PLAT_WRITE, PLAT_CREATE_ALWAYS);
        ok = f && plat_file_write(f, packed, size, &put) && put == size;
        if (f)
            plat_file_close(f);
    }
    if (data)
        winfree(data);
    if (packed)
        winfree(packed);
    return ok;
}

static int pak_read(const char *pak, const char *save)
{
    PlatFile f = plat_file_open(pak, PLAT_READ, PLAT_OPEN_EXISTING);
    if (!f)
        return 0;
    uint32_t size = plat_file_size(f), got = 0, put = 0;
    uint8_t *packed = winmalloc(size > 8 ? size : 8, 1), *data = NULL;
    int ok = packed && size > 8 && plat_file_read(f, packed, size, &got) && got == size && P(uint32_t, packed, 0) == PAK_MAGIC;
    plat_file_close(f);
    if (ok) {
        uint32_t raw = P(uint32_t, packed, 4);
        data = winmalloc(raw ? raw : 1, 1);
        ok = data && unpack(packed + 8, size - 8, data, raw);
        if (ok) {
            f = plat_file_open(save, PLAT_WRITE, PLAT_CREATE_ALWAYS);
            ok = f && plat_file_write(f, data, raw, &put) && put == raw;
            if (f)
                plat_file_close(f);
        }
    }
    if (data)
        winfree(data);
    if (packed)
        winfree(packed);
    return ok;
}

/* the host picked entry `index` of its list for player `to` (0: everyone): a save goes
 * to them (NETPLAY's file transfer, acknowledged piece by piece) while they wait in the
 * lobby */
void __cdecl netresume_choose(uint32_t to, int32_t index)
{
    static int32_t packed = -1;
    char pak[0x200];
    if (!IS_HOST || !IS_NET)
        return;
    g_chosen = save_index(index);
    if (g_chosen < 0)
        return;
    pak_path(pak);
    if (packed != g_chosen) {
        packed = -1;
        if (!pak_write(g_saves[g_chosen].path, pak))
            return;
        packed = g_chosen;
    }
    send_file(NET_SESSION, to, pak);
}

/* the host, as the match starts: 1 when it resumes a save */
int __cdecl netresume_send(void)
{
    return IS_HOST && IS_NET && g_chosen >= 0;
}

/* ---- loading ---- */

/* every machine, given the start message with RESUME_MARK: the save loaded */
int __cdecl netresume_load(void)
{
    char path[0x200], dir[0x104], pak[0x200];
    int temp = !IS_HOST;
    if (IS_HOST) {
        if (g_chosen < 0)
            return 0;
        crt_strcpy(path, g_saves[g_chosen].path);
    } else {
        save_dir(dir, sizeof dir);
        str_printf(path, "%s%s", dir, TEMP_NAME);
        pak_path(pak);
        int got = pak_read(pak, path);
        plat_file_delete(pak);
        if (!got)
            return 0;
    }
    g_local = I(uint32_t, 0x1b65);
    g_count[0] = I(uint32_t, 0x1b1b);
    g_count[1] = I(uint32_t, 0x1b17);
    for (int p = 0; p < 8; p++) {
        g_flags[p] = I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7);
        g_kind[p] = I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b69);
        memcpy(g_names[p], g_iso + p * ISO_PLAYER_SIZE + 0x1b6d, NAME_SIZE);
    }
    skirmish_resume_begin();
    g_saved_ai = 0;
    int ok = 0;
    if (save_open(path)) {
        /* loaded as in a single-player game: the units it makes send no network messages
         * (every machine loads the same), which would wait for a tick the match is not at */
        int32_t net = IS_NET;
        IS_NET = 0;
        g_restore = 1;
        ok = save_load_chunks();
        g_restore = 0;
        IS_NET = net;
        /* the network tick from 0 again, as for any match: until it starts, the main loop
         * hands on the messages only at tick 0 */
        I(uint32_t, 0x17dd) = 0;
        save_close();
    }
    if (ok) {
        /* the start pods are objects of the map, which a save does not keep */
        for (int32_t p = 0; p < I(int32_t, 0x1b1f); p++) {
            if (!(I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7) & 0x200))
                continue;
            int32_t kind = I(uint8_t, p * ISO_PLAYER_SIZE + 0x1b9f) + 0x78;
            uint8_t *objs = IP(uint8_t *, 0x1930);
            int32_t info = P(int32_t, PTR32_AT(uint8_t *, objs, 0), P(int32_t, objs, 0x2c) * kind * 4 + 0xc);
            IsoAddObjectC(g_iso, kind, I(int32_t, p * ISO_PLAYER_SIZE + 0x2dc3), I(int32_t, p * ISO_PLAYER_SIZE + 0x2dc7),
                          (uint32_t)info, -1, -1);
        }
        if (g_plan)
            skirmish_state_set(g_plan);
    }
    if (g_plan)
        winfree(g_plan);
    g_plan = NULL;
    skirmish_resume_end(g_saved_ai);
    if (temp)
        plat_file_delete(path);
    return ok;
}
