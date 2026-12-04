/* The platform layer on POSIX: the registry, which only the scripts use (and the engine's
 * look at the Windows 95 display settings, which Wine doesn't have either). It is kept in
 * C:\WINDOWS\Registry.ini, through the layer's .ini functions: a section per key
 * ("HKEY_CURRENT_USER\Software\..."), "k=1" marking that the key exists, and each value as
 * "v:<name>=<type>:<data in hex>". Results are Windows' error codes. */
#include "../platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define REG_FILE "Registry.ini"
#define ERROR_OK 0
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_INVALID_HANDLE 6
#define ERROR_MORE_DATA 234
#define ERROR_ACCESS_DENIED 5

struct PlatKey {
    char path[600];
};

static const char *root_name(PlatKey k)
{
    switch ((uintptr_t)k) {
    case 0x80000000u: return "HKEY_CLASSES_ROOT";
    case 0x80000001u: return "HKEY_CURRENT_USER";
    case 0x80000002u: return "HKEY_LOCAL_MACHINE";
    case 0x80000003u: return "HKEY_USERS";
    case 0x80000005u: return "HKEY_CURRENT_CONFIG";
    default: return NULL;
    }
}

/* the full name of `path` under k, without a final backslash; 0 if k is not a key */
static int key_name(PlatKey k, const char *path, char *out, size_t n)
{
    const char *root = root_name(k);
    const char *base = root ? root : (uintptr_t)k >= 0x10000 ? k->path : NULL;
    if (!base)
        return 0;
    if (path && *path == '\\')
        path++;
    snprintf(out, n, path && *path ? "%s\\%s" : "%s", base, path ? path : "");
    size_t len = strlen(out);
    while (len && out[len - 1] == '\\')
        out[--len] = 0;
    return 1;
}

/* the key exists: its section, or a key below it */
static int key_exists(const char *name)
{
    if (!strchr(name, '\\'))
        return 1; /* a root */
    char *list = malloc(1 << 16);
    if (!list)
        return 0;
    plat_ini_string(NULL, NULL, "", list, 1 << 16, REG_FILE);
    size_t len = strlen(name);
    int found = 0;
    for (char *s = list; *s && !found; s += strlen(s) + 1)
        found = !strcasecmp(s, name) || (!strncasecmp(s, name, len) && s[len] == '\\');
    free(list);
    return found;
}

static PlatKey key_new(const char *name)
{
    PlatKey k = malloc(sizeof *k);
    if (k)
        snprintf(k->path, sizeof k->path, "%s", name);
    return k;
}

int plat_reg_open(PlatKey root, const char *path, PlatKey *out)
{
    char name[600];
    if (!key_name(root, path, name, sizeof name))
        return ERROR_INVALID_HANDLE;
    if (!key_exists(name))
        return ERROR_FILE_NOT_FOUND;
    return (*out = key_new(name)) ? ERROR_OK : ERROR_ACCESS_DENIED;
}

int plat_reg_create(PlatKey root, const char *path, PlatKey *out)
{
    char name[600];
    if (!key_name(root, path, name, sizeof name))
        return ERROR_INVALID_HANDLE;
    if (strchr(name, '\\') && !key_exists(name) && !plat_ini_write(name, "k", "1", REG_FILE))
        return ERROR_ACCESS_DENIED;
    return (*out = key_new(name)) ? ERROR_OK : ERROR_ACCESS_DENIED;
}

static int hex(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

int plat_reg_get(PlatKey k, const char *name, void *out, uint32_t *size)
{
    char key[600], entry[300];
    if (!key_name(k, NULL, key, sizeof key))
        return ERROR_INVALID_HANDLE;
    snprintf(entry, sizeof entry, "v:%s", name ? name : "");
    char *v = malloc(1 << 16);
    if (!v)
        return ERROR_ACCESS_DENIED;
    if (!plat_ini_string(key, entry, "", v, 1 << 16, REG_FILE)) {
        free(v);
        return ERROR_FILE_NOT_FOUND;
    }
    const char *p = strchr(v, ':');
    p = p ? p + 1 : v;
    uint32_t len = (uint32_t)(strlen(p) / 2);
    int r = ERROR_OK;
    if (out) {
        if (len > *size) {
            r = ERROR_MORE_DATA;
        } else {
            for (uint32_t i = 0; i < len; i++)
                ((uint8_t *)out)[i] = (uint8_t)(hex(p[2 * i]) << 4 | hex(p[2 * i + 1]));
        }
    }
    *size = len;
    free(v);
    return r;
}

int plat_reg_set(PlatKey k, const char *name, uint32_t type, const void *data, uint32_t size)
{
    char key[600], entry[300];
    if (!key_name(k, NULL, key, sizeof key))
        return ERROR_INVALID_HANDLE;
    snprintf(entry, sizeof entry, "v:%s", name ? name : "");
    char *v = malloc(16 + 2 * (size_t)size);
    if (!v)
        return ERROR_ACCESS_DENIED;
    int at = sprintf(v, "%u:", type);
    for (uint32_t i = 0; i < size; i++)
        at += sprintf(v + at, "%02x", ((const uint8_t *)data)[i]);
    int ok = plat_ini_write(key, entry, v, REG_FILE);
    free(v);
    return ok ? ERROR_OK : ERROR_ACCESS_DENIED;
}

/* RegDeleteKey: only a key without keys below it */
int plat_reg_delete_key(PlatKey k, const char *path)
{
    char name[600];
    if (!key_name(k, path, name, sizeof name))
        return ERROR_INVALID_HANDLE;
    if (!key_exists(name))
        return ERROR_FILE_NOT_FOUND;
    char *list = malloc(1 << 16);
    if (!list)
        return ERROR_ACCESS_DENIED;
    plat_ini_string(NULL, NULL, "", list, 1 << 16, REG_FILE);
    size_t len = strlen(name);
    int has_keys = 0;
    for (char *s = list; *s; s += strlen(s) + 1)
        if (!strncasecmp(s, name, len) && s[len] == '\\')
            has_keys = 1;
    free(list);
    if (has_keys)
        return ERROR_ACCESS_DENIED;
    return plat_ini_write(name, NULL, NULL, REG_FILE) ? ERROR_OK : ERROR_ACCESS_DENIED;
}

int plat_reg_delete_value(PlatKey k, const char *name)
{
    char key[600], entry[300], probe[4];
    if (!key_name(k, NULL, key, sizeof key))
        return ERROR_INVALID_HANDLE;
    snprintf(entry, sizeof entry, "v:%s", name ? name : "");
    if (!plat_ini_string(key, entry, "", probe, sizeof probe, REG_FILE))
        return ERROR_FILE_NOT_FOUND;
    return plat_ini_write(key, entry, NULL, REG_FILE) ? ERROR_OK : ERROR_ACCESS_DENIED;
}

void plat_reg_close(PlatKey k)
{
    if ((uintptr_t)k >= 0x10000 && !root_name(k))
        free(k);
}
