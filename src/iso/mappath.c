/* The game logic, 0x100480f7-0x10048230: a map file's full path, and which clock a match
 * runs on. */
#include "iso_core.h"
#include "mappath.h"
#include "misc.h"

#define g_strcpy ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c70)
#define g_strcat ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c80)
#define g_strlen ORIG(size_t(__cdecl *)(const char *), 0x100f5750)
#define game_clock ORIG(uint32_t(__cdecl *)(void), 0x1008cdf0)
#define paused_clock ORIG(uint32_t(__cdecl *)(void), 0x1008ce4e)
#define INI_STR(sec, key, def, out, n, file)                                                    \
    GetPrivateProfileStringA((const char *)ORIG_PTR(sec), (const char *)ORIG_PTR(key),         \
                             (const char *)ORIG_PTR(def), out, n, (const char *)ORIG_PTR(file))

/* 0x100480f7: dominion.ini's MapsDir with `name` after it, "\\" made "\". Unless `as_is`,
 * the last three characters become the scenario's extension: "SDL" when scenarios are read
 * as text (iso+0xd9da), otherwise "SDC". A path starting with "." loses the dot and goes
 * after the current directory. The result to `out` */
void __cdecl map_path(const char *name, char *out, int as_is)
{
    char path[0x100], cwd[0x100];
    INI_STR(0x10139e48, 0x10139e40, 0x10139e3c, path, 0x100, 0x10139e2c); /* Dominion, MapsDir */
    g_strcat(path, name);
    path_unescape(path);
    if (!as_is) {
        const char *ext = (const char *)ORIG_PTR(I(int32_t, 0xd9da) ? 0x10139e54 : 0x10139e58);
        g_strcpy(path + g_strlen(path) - 3, ext);
    }
    if (path[0] == '.') {
        size_t n = g_strlen(path); /* the terminator moves too */
        for (size_t i = 0; i < n; i++)
            path[i] = path[i + 1];
        GetCurrentDirectoryA(0x100, cwd);
        g_strcat(cwd, path);
        g_strcpy(out, cwd);
    } else {
        g_strcpy(out, path);
    }
}

/* 0x10048230: the paused clock while the game is paused (iso+0x17e), else the game's */
uint32_t __cdecl match_clock(void)
{
    return I(uint8_t, 0x17e) ? paused_clock() : game_clock();
}
