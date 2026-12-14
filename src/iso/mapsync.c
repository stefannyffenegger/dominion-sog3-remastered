/* The game logic, 0x10031996-0x1003254f and 0x10048031: before a multiplayer match the
 * host tells the players which map it chose and describes its two files (the .wxp and the
 * scenario), and each player answers whether it has them and whether they are the same;
 * a file error message. */
#include "iso_core.h"
#include "mapsync.h"
#include "editor.h"
#include "misc.h"
#include "mappath.h"
#include "msgbox.h"
#include "crt.h"
#include "imports.h"
#include "platform.h"
#include "strfmt.h"

#define dp_send ((uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t))imp_DPSendMsg)
#define g_strcpy crt_strcpy
#define g_strcat crt_strcat
#define g_malloc ((void *(__stdcall *)(size_t, int))imp_winmalloc)
#define g_free ((void(__stdcall *)(void *))imp_winfree)
#define strlen crt_strlen
#define strcmp crt_strcmp

#define NET_SESSION I(uint32_t, 0x1816)
#define MAP_NAME IP(char *, 0x18f0)     /* the chosen map's name, 260 bytes */
#define MAP_NAME_SET(v_) IP_SET(char *, 0x18f0, v_)
#define MAP_NAME_OWN I(int32_t, 0x179f) /* that buffer is ours */
#define SDL_OVERRIDE I(uint32_t, 0xd9da) /* scenarios as text (.sdl), not compiled (.sdc) */
#define MAP_HEADER 0xbf40               /* the host's first 128 bytes of the .wxp */
#define MAP_PROBLEM I(uint8_t, 0xbfc0)
#define MSG_NAME 0xbba
#define MSG_INFO 0xbbb
#define MSG_EXISTS 0xbbc
#define MSG_VALID 0xbbd


/* 0x10048031: a message box "File Error: <name>" with the system's text for the last
 * error. Not reached by a test. */
void __cdecl file_missing(const char *name)
{
    char sys[256], text[256];
    plat_last_error_text(sys, sizeof sys);
    crt_strcpy(text, (const char *)ORIG_PTR(0x10139e08));
    crt_strcat(text, name);
    crt_strcat(text, (const char *)ORIG_PTR(0x10139e18));
    crt_strcat(text, sys);
    message_box(0, text, (const char *)ORIG_PTR(0x10139e20), 0);
}
/* what the host sends about its files */
#pragma pack(push, 1)
typedef struct {
    char header[0x80];
    PlatFileTime wxp_times[3];
    PlatFileTime scn_created, scn_accessed, scn_written;
    DWORD wxp_size, scn_size;
    uint32_t sdl_override;
} MapInfo;
#pragma pack(pop)

static void name_buffer(void)
{
    if (!MAP_NAME_OWN) {
        g_free(MAP_NAME);
        MAP_NAME_SET(NULL);
    }
    if (!MAP_NAME) {
        MAP_NAME_SET(g_malloc(0x104, 1));
        MAP_NAME_OWN = 1;
    }
}

/* 0x10031996: the host named a map: keep the name and answer which of its two files exist */
uint32_t __cdecl map_receive_name(uint8_t *iso, uint32_t player, const char *name)
{
    char path[0x104];
    uint32_t exists[2];
    g_iso_SET(iso);
    if (!name || !*name)
        return 1;
    map_path(name, path, 1);
    name_buffer();
    g_strcpy(MAP_NAME, name);
    exists[0] = plat_mmio_open(path, PLAT_MMIO_EXIST) != 0;
    plat_ini_string((const char *)ORIG_PTR(0x10136c5c), (const char *)ORIG_PTR(0x10136c54), (const char *)ORIG_PTR(0x10136c50), path, 0x100, (const char *)ORIG_PTR(0x10136c40));
    g_strcat(path, name);
    path_unescape(path);
    /* the extension is replaced: SDL or SDC */
    g_strcpy(path + strlen(path) - 3, (const char *)ORIG_PTR(SDL_OVERRIDE ? 0x10136c68 : 0x10136c6c));
    DebugStr((const char *)ORIG_PTR(0x10136ca0), player, path);
    exists[1] = plat_mmio_open(path, PLAT_MMIO_EXIST) != 0;
    DebugStr((const char *)ORIG_PTR(0x10136cd0), exists[0]);
    DebugStr((const char *)ORIG_PTR(0x10136ce4), exists[1]);
    dp_send(NET_SESSION, player, 1, MSG_EXISTS, exists, sizeof exists);
    return dp_send(NET_SESSION, player, 1, MSG_NAME, name, strlen(name) + 1);
}

/* 0x10031c81: the host described its files: compare them with ours and answer. The .wxp
 * must have the same header and size, the scenario the same size and write time. Bits of
 * the problem byte: 1 no .wxp, 2 a different one, 0x20 no scenario, 0x10 a different one */
void __cdecl map_receive_info(uint8_t *iso, uint32_t player, const uint8_t *info)
{
    const MapInfo *m = (const MapInfo *)info;
    uint32_t valid[2] = {0, 0};
    char path[0x100], head[0x80];
    PlatFileTime created, accessed, written;
    uint32_t size, got;
    PlatFile f;
    g_iso_SET(iso);
    name_buffer();
    SDL_OVERRIDE = m->sdl_override;
    memcpy(g_iso + MAP_HEADER, info, 0x80);
    if (!*MAP_NAME) {
        valid[0] = valid[1] = 1;
        dp_send(NET_SESSION, player, 1, MSG_VALID, valid, sizeof valid);
        return;
    }
    map_path(MAP_NAME, path, 1);
    MAP_PROBLEM = 0;
    f = plat_file_open(path, PLAT_READ, PLAT_OPEN_EXISTING);
    if (f == NULL) {
        file_missing(path);
        MAP_PROBLEM = 1;
    } else {
        plat_file_times(f, &created, &accessed, &written);
        size = plat_file_size(f);
        plat_file_read(f, head, 0x80, &got);
        plat_file_close(f);
        valid[0] = got == 0x80 && !memcmp(head, g_iso + MAP_HEADER, 0x80) && m->wxp_size == size;
        if (!valid[0])
            MAP_PROBLEM = 2;
    }
    map_path(MAP_NAME, path, 0);
    f = plat_file_open(path, PLAT_READ, PLAT_OPEN_EXISTING);
    if (f == NULL) {
        MAP_PROBLEM |= 0x20;
        file_missing(path);
    } else {
        plat_file_times(f, &created, &accessed, &written);
        size = plat_file_size(f);
        plat_file_close(f);
        valid[1] = m->scn_size == size && written.low == m->scn_written.low && written.high == m->scn_written.high; /* CompareFileTime == 0 */
        if (!valid[1])
            MAP_PROBLEM |= 0x10;
    }
    dp_send(NET_SESSION, player, 1, MSG_VALID, valid, sizeof valid);
}

/* 0x10032169: the host describes its two files to a player */
uint32_t __cdecl map_send_info(uint8_t *iso, uint32_t player, const char *name)
{
    char path[0x100];
    MapInfo m;
    uint32_t got;
    PlatFile f;
    g_iso_SET(iso);
    if (!I(int32_t, 0x148))
        return 1;
    m.sdl_override = plat_ini_int((const char *)ORIG_PTR(0x10136de4), (const char *)ORIG_PTR(0x10136dd8), 0, (const char *)ORIG_PTR(0x10136dc8));
    SDL_OVERRIDE = m.sdl_override;
    editor_map_chosen(name); /* (ours) a blank map of the editor: its files */
    map_path(name, path, 1);
    if (!name || !*name)
        return 1;
    f = plat_file_open(path, PLAT_READ, PLAT_OPEN_EXISTING);
    if (f == NULL) {
        file_missing(path);
        return 0;
    }
    plat_file_times(f, &m.wxp_times[0], &m.wxp_times[1], &m.wxp_times[2]);
    m.wxp_size = plat_file_size(f);
    plat_file_read(f, m.header, 0x80, &got);
    plat_file_close(f);
    if (got != 0x80) {
        message_box(0, (const char *)ORIG_PTR(0x10136e20), (const char *)ORIG_PTR(0x10136e14), 0);
        return 0;
    }
    if (strcmp(m.header, (const char *)ORIG_PTR(0x10136e34)) && strcmp(m.header, (const char *)ORIG_PTR(0x10136e38))) {
        str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x10136e3c), m.header);
        message_box(0, (const char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x10136e58), 0);
        return 0;
    }
    map_path(name, path, 0);
    f = plat_file_open(path, PLAT_READ, PLAT_OPEN_EXISTING);
    if (f == NULL) {
        file_missing(path);
        return 0;
    }
    plat_file_times(f, &m.scn_created, &m.scn_accessed, &m.scn_written);
    m.scn_size = plat_file_size(f);
    plat_file_close(f);
    return dp_send(NET_SESSION, player, 1, MSG_INFO, &m, sizeof m);
}

/* 0x100324ba, 0x10032503: a player's answers, only noted in the debug output */
uint32_t __cdecl map_note_exists(uint8_t *iso, uint32_t player, uint32_t exists)
{
    g_iso_SET(iso);
    DebugStr((const char *)ORIG_PTR(0x10136ebc), player, exists);
    return 1;
}

uint32_t __cdecl map_note_valid(uint8_t *iso, uint32_t player, uint32_t valid)
{
    g_iso_SET(iso);
    DebugStr((const char *)ORIG_PTR(0x10136eec), player, valid);
    return 1;
}
