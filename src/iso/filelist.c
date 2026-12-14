/* The game logic, 0x100221d9-0x100229d0: the list of map files for the menus
 * (IsoBuildFileList, IsoBuildFileListIni): 0x104-byte names at 0x18f0, sorted, their
 * count at 0x179f. In a multiplayer game other than the host the list is kept. */
#include "iso_core.h"
#include "misc.h"
#include "filelist.h"
#include "netresume.h"
#include "editor.h"
#include "msgbox.h"
#include "crt.h"
#include "platform.h"
#include "strfmt.h"

#define g_strlen crt_strlen
#define g_strcmpi crt_strcmpi
#define g_qsort crt_qsort
#define name_compare FN(0x1004e9d2)

#define ISO_FILES 0x18f0
#define ISO_FILE_COUNT 0x179f
#define NAME(i) ((char *)IP(uint8_t *, ISO_FILES) + (i) * 0x104)

/* 0x100221d9: whether `name` is one of the ini file's entries "<key>1".."<key>n" of
 * section `section` */
int __cdecl file_listed(const char *name, const char *ini, const char *key, const char *section, uint32_t n)
{
    char *value = winmalloc(0x104, 1), *entry;
    if (!value || !(entry = winmalloc(0x104, 1)))
        return 0;
    for (uint32_t i = 0; i < n; i++) {
        str_printf(entry, (const char *)ORIG_PTR(0x101314e4), key, i + 1);
        plat_ini_string(section, entry, (const char *)ORIG_PTR(0x101314ec), value, 0x104, ini);
        if (g_strlen(value) && !g_strcmpi(name, value)) {
            winfree(entry);
            winfree(value);
            return 1;
        }
    }
    winfree(entry);
    winfree(value);
    return 0;
}

static int keep_list(void)
{
    return !I(int32_t, 0x148) && I(int, 0x175);
}

static int list_failed(PlatFind find)
{
    winfree(IP(void *, ISO_FILES));
    IP_SET(void *, ISO_FILES, NULL);
    I(int32_t, ISO_FILE_COUNT) = 0;
    plat_find_close(find);
    return 0;
}

/* 0x100222e6: the files matching pattern string `pattern_id` that the ini file
 * (string `ini_id`) lists in section `section_id` as "<key>1".."<key>n" */
uint32_t __stdcall IsoBuildFileListIni(uint8_t *iso, uint32_t pattern_id, uint32_t key_id, uint32_t ini_id,
                                       uint32_t section_id, uint32_t n)
{
    PlatFindData fd;
    g_iso_SET(iso);
    if (keep_list())
        return *IP(char *, ISO_FILES) != 0;
    const char *pattern = RtGetString(IP(void *, ISO_APP), pattern_id);
    const char *key = RtGetString(IP(void *, ISO_APP), key_id);
    const char *ini = RtGetString(IP(void *, ISO_APP), ini_id);
    const char *section = RtGetString(IP(void *, ISO_APP), section_id);
    PlatFind find = plat_find_first(pattern, &fd);
    if (!find) /* the original closes the invalid handle too */
        return 0;
    uint32_t count = file_listed(fd.name, ini, key, section, n) != 0;
    int files = 1;
    while (plat_find_next(find, &fd) == 1) {
        if (file_listed(fd.name, ini, key, section, n))
            count++;
        files++;
    }
    if (IP(void *, ISO_FILES)) {
        winfree(IP(void *, ISO_FILES));
        IP_SET(void *, ISO_FILES, NULL);
        I(int32_t, ISO_FILE_COUNT) = 0;
    }
    IP_SET(void *, ISO_FILES, winmalloc(count * 0x104, 1));
    find = plat_find_first(pattern, &fd);
    int listed = file_listed(fd.name, ini, key, section, n);
    if (listed)
        str_copy(NAME(0), fd.name);
    uint32_t at = listed != 0;
    for (int i = 1; i < files; i++) {
        if (!plat_find_next(find, &fd))
            return list_failed(find);
        if (file_listed(fd.name, ini, key, section, n)) {
            str_copy(NAME(at), fd.name);
            at++;
        }
    }
    I(uint32_t, ISO_FILE_COUNT) = count;
    plat_find_close(find);
    g_qsort(IP(void *, ISO_FILES), I(uint32_t, ISO_FILE_COUNT), 0x104, name_compare);
    return count;
}

/* 0x100226f0: all files matching pattern string `pattern_id` */
int __stdcall IsoBuildFileList(uint8_t *iso, uint32_t pattern_id)
{
    PlatFindData fd;
    g_iso_SET(iso);
    DebugStr((const char *)ORIG_PTR(0x101314f0));
    if (keep_list())
        return *IP(char *, ISO_FILES) != 0;
    const char *pattern = RtGetString(IP(void *, ISO_APP), pattern_id);
    PlatFind find = plat_find_first(pattern, &fd);
    if (!find) /* the original closes the invalid handle too */
        return 0;
    int count = 1;
    while (plat_find_next(find, &fd) == 1)
        count++;
    if (IP(void *, ISO_FILES)) {
        winfree(IP(void *, ISO_FILES));
        IP_SET(void *, ISO_FILES, NULL);
    }
    IP_SET(void *, ISO_FILES, winmalloc((SIZE_T)(count * 0x104), 1));
    find = plat_find_first(pattern, &fd);
    str_copy(NAME(0), fd.name);
    for (int i = 1; i < count; i++) {
        if (!plat_find_next(find, &fd))
            return list_failed(find);
        str_copy(NAME(i), fd.name);
    }
    I(int32_t, ISO_FILE_COUNT) = count;
    plat_find_close(find);
    g_qsort(IP(void *, ISO_FILES), I(uint32_t, ISO_FILE_COUNT), 0x104, name_compare);
    editor_list_files(); /* (ours) the editor's blank maps */
    netresume_list(); /* (ours) the host's network saves after the maps */
    return I(int32_t, ISO_FILE_COUNT);
}

#define g_strcmp crt_strcmp
#define g_memcmp memcmp

/* the info a map header gives: tile set, players, height, width */
static void header_info(const uint8_t *h, uint32_t *info)
{
    info[0] = h[0x2e];
    info[1] = h[0x2f];
    info[2] = P(uint32_t, h, 0x38) & 0xffff;
    info[3] = P(uint32_t, h, 0x38) >> 16;
}

/* 0x100229d0: the index in the file list of the current scenario's name (0xbfd9), or
 * -1 */
int __stdcall IsoGetSDLFilenameIndex(uint8_t *iso, uint32_t var)
{
    char name[0x104];
    g_iso_SET(iso);
    RtGetVariableString(IP(void *, ISO_APP), var);
    for (int i = 0; i < I(int32_t, ISO_FILE_COUNT); i++) {
        str_copy(name, NAME(i));
        if (!g_strcmpi((const char *)(g_iso + 0xbfd9), name))
            return i;
    }
    return -1;
}

/* 0x10022afd: the header of map `index` of the file list (in folder variable
 * `dir_var`): its name (without extension) into variable `name_var`, its title into
 * `title_var`, tile set, players and size into info[4], whether it is a .wxm into
 * *is_wxm. A multiplayer client checks the host's map (the first entry) against the
 * header it has. Returns 0 only when the client lacks the file. */
int __stdcall IsoGetWXPInfo(uint8_t *iso, int index, uint32_t dir_var, uint32_t name_var, uint32_t title_var,
                            uint32_t *info, int *is_wxm)
{
    char path[0x104];
    uint8_t h[0x80];
    int rc;
    g_iso_SET(iso);
    char *name = RtGetVariableString(IP(void *, ISO_APP), name_var);
    char *title = RtGetVariableString(IP(void *, ISO_APP), title_var);
    char *dir = RtGetVariableString(IP(void *, ISO_APP), dir_var);
    DebugStr((const char *)ORIG_PTR(0x101315d0), index);
    DebugStr((const char *)ORIG_PTR(0x101315e8), dir);
    if (!IP(void *, ISO_FILES))
        return 1;
    str_copy(path, dir);
    if (!I(int32_t, 0x148) && I(int, 0x175) && *IP(char *, ISO_FILES)) {
        str_copy(name, NAME(0));
        str_cat(path, name);
        name[g_strlen(name) - 4] = 0;
        path_unescape(path);
        PlatMmio f = plat_mmio_open(path, 0);
        if (!f) {
            rc = 0;
            memcpy(h, g_iso + 0xbf40, 0x80);
            DebugStr((const char *)ORIG_PTR(0x101315f4), path);
        } else {
            LONG got = plat_mmio_read(f, (HPSTR)h, 0x80);
            plat_mmio_close(f);
            if (got != 0x80) {
                str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x10131608), path);
                message_box(0, (const char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x1013161c), 0);
                return 1;
            }
            if (g_strcmp((const char *)h, (const char *)ORIG_PTR(0x10131628)) &&
                g_strcmp((const char *)h, (const char *)ORIG_PTR(0x1013162c))) {
                str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x10131630), path, h);
                message_box(0, (const char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x1013164c), 0);
                return 1;
            }
            if (g_memcmp(h, g_iso + 0xbf40, 0x80))
                return 1;
            rc = 1;
        }
    } else {
        if (index < 0 || index > I(int32_t, ISO_FILE_COUNT))
            return 1;
        str_copy(name, NAME(index));
        str_cat(path, name);
        name[g_strlen(name) - 4] = 0;
        if (editor_new_info(name, title, info)) { /* (ours) a blank map of the editor */
            *is_wxm = 1;
            return 1;
        }
        path_unescape(path);
        memset(h, 0, 0x80);
        PlatMmio f = plat_mmio_open(path, 0);
        if (!f) {
            DebugStr((const char *)ORIG_PTR(0x10131658), path);
            return 1;
        }
        LONG got = plat_mmio_read(f, (HPSTR)h, 0x80);
        if (got != 0x80 || (g_strcmp((const char *)h, (const char *)ORIG_PTR(0x1013166c)) &&
                            g_strcmp((const char *)h, (const char *)ORIG_PTR(0x10131670)))) {
            plat_mmio_close(f);
            return 1;
        }
        plat_mmio_close(f);
        rc = 1;
    }
    str_copy(title, (const char *)h + 6);
    netresume_title(index, name, title); /* (ours) */
    header_info(h, info);
    *is_wxm = !g_strcmp((const char *)h, (const char *)ORIG_PTR(0x10131674));
    return rc;
}

/* 0x10023014: a map file's tile set, players and size into info[4] */
int __cdecl map_file_info(char *path, uint32_t *info)
{
    uint8_t h[0x80];
    PlatMmio f = plat_mmio_open(path, 0);
    if (!f)
        return 0;
    LONG got = plat_mmio_read(f, (HPSTR)h, 0x80);
    if (got == 0x80 && (!g_strcmp((const char *)h, (const char *)ORIG_PTR(0x10131678)) ||
                        !g_strcmp((const char *)h, (const char *)ORIG_PTR(0x1013167c)))) {
        plat_mmio_close(f);
        header_info(h, info);
        return 1;
    }
    plat_mmio_close(f);
    return 0;
}

/* 0x10023118 */
int __stdcall IsoFreeFileList(uint8_t *iso)
{
    g_iso_SET(iso);
    DebugStr((const char *)ORIG_PTR(0x10131680));
    if (IP(void *, ISO_FILES)) {
        winfree(IP(void *, ISO_FILES));
        IP_SET(void *, ISO_FILES, NULL);
    }
    I(int32_t, ISO_FILE_COUNT) = 0;
    return 1;
}

#define path_to_save_dir ((void(__cdecl *)(char *))(void *)&escape_backslashes)

/* 0x10023ee6: renames the file of string `from_id` to that of string `to_id` (the
 * state pointer is not taken from the first argument) */
MMRESULT __cdecl IsoRenameFile(uint8_t *iso, uint32_t from_id, uint32_t to_id)
{
    (void)iso;
    const char *from = RtGetString(IP(void *, ISO_APP), from_id);
    const char *to = RtGetString(IP(void *, ISO_APP), to_id);
    return plat_mmio_rename(from, to);
}

/* 0x10023f5a: deletes the file of string `name_id` (`in_save_dir`: in the save folder) */
BOOL __cdecl IsoDeleteFile(uint8_t *iso, uint32_t name_id, int in_save_dir)
{
    char path[0x104];
    (void)iso;
    str_copy(path, RtGetString(IP(void *, ISO_APP), name_id));
    if (in_save_dir)
        path_to_save_dir(path);
    return plat_file_delete(path);
}

/* 0x10023ff9: copies the current scenario's name into string `name_id` */
void __cdecl IsoGetMapFilename(uint8_t *iso, uint32_t name_id)
{
    g_iso_SET(iso);
    str_copy((char *)RtGetString(IP(void *, ISO_APP), name_id), (const char *)(g_iso + 0x1994));
}
