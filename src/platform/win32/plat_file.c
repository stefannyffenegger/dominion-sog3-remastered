/* The platform layer on Windows: files, mmio, .ini files and the registry (../platform.h).
 * Each function is the Windows call the modules made before. */
#include "../platform.h"
#include <windows.h>
#include <mmsystem.h>
#include "platform.h"

typedef char time_size_check[sizeof(PlatFileTime) == sizeof(FILETIME) ? 1 : -1];

static HANDLE H(PlatFile f) { return f ? (HANDLE)f : INVALID_HANDLE_VALUE; }

PlatFile plat_file_open(const char *path, uint32_t access, int how)
{
    static const DWORD create[] = {OPEN_EXISTING, CREATE_ALWAYS, CREATE_NEW, OPEN_ALWAYS};
    DWORD a = (access & PLAT_READ ? GENERIC_READ : 0) | (access & PLAT_WRITE ? GENERIC_WRITE : 0);
    HANDLE h = CreateFileA(path, a, (access & PLAT_SHARE_READ ? FILE_SHARE_READ : 0) | (access & PLAT_SHARE_WRITE ? FILE_SHARE_WRITE : 0), NULL, create[how],
                           FILE_ATTRIBUTE_NORMAL, NULL);
    return h == INVALID_HANDLE_VALUE ? NULL : (PlatFile)h;
}

int plat_file_read(PlatFile f, void *buf, uint32_t n, uint32_t *done)
{
    DWORD d = 0;
    BOOL ok = ReadFile(H(f), buf, n, &d, NULL);
    if (done)
        *done = d;
    return ok != 0;
}

int plat_file_write(PlatFile f, const void *buf, uint32_t n, uint32_t *done)
{
    DWORD d = 0;
    BOOL ok = WriteFile(H(f), buf, n, &d, NULL);
    if (done)
        *done = d;
    return ok != 0;
}

uint32_t plat_file_seek(PlatFile f, int32_t offset, int whence)
{
    return SetFilePointer(H(f), offset, NULL, whence == 0 ? FILE_BEGIN : whence == 1 ? FILE_CURRENT : FILE_END);
}

uint32_t plat_file_size(PlatFile f) { return GetFileSize(H(f), NULL); }

int plat_file_times(PlatFile f, PlatFileTime *c, PlatFileTime *a, PlatFileTime *w)
{
    return GetFileTime(H(f), (FILETIME *)c, (FILETIME *)a, (FILETIME *)w) != 0;
}

int plat_file_set_times(PlatFile f, const PlatFileTime *c, const PlatFileTime *a, const PlatFileTime *w)
{
    return SetFileTime(H(f), (const FILETIME *)c, (const FILETIME *)a, (const FILETIME *)w) != 0;
}

void plat_file_close(PlatFile f)
{
    if (f)
        CloseHandle((HANDLE)f);
}

const void *plat_file_map(PlatFile f)
{
    HANDLE m = CreateFileMappingA(H(f), NULL, PAGE_READONLY, 0, 0, NULL);
    if (!m)
        return NULL;
    const void *v = MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0);
    CloseHandle(m); /* the view keeps the mapping */
    return v;
}

void plat_file_unmap(const void *view) { UnmapViewOfFile(view); }

uint32_t plat_file_attributes(const char *path) { return GetFileAttributesA(path); }
int plat_file_set_attributes(const char *path, uint32_t attributes) { return SetFileAttributesA(path, attributes) != 0; }
int plat_file_delete(const char *path) { return DeleteFileA(path) != 0; }

static void find_data(PlatFindData *d, const WIN32_FIND_DATAA *w)
{
    d->attributes = w->dwFileAttributes;
    d->size = w->nFileSizeLow;
    lstrcpynA(d->name, w->cFileName, sizeof d->name);
}

PlatFind plat_find_first(const char *pattern, PlatFindData *d)
{
    WIN32_FIND_DATAA w;
    HANDLE h = FindFirstFileA(pattern, &w);
    if (h == INVALID_HANDLE_VALUE)
        return NULL;
    find_data(d, &w);
    return (PlatFind)h;
}

int plat_find_next(PlatFind f, PlatFindData *d)
{
    WIN32_FIND_DATAA w;
    if (!FindNextFileA((HANDLE)f, &w))
        return 0;
    find_data(d, &w);
    return 1;
}

void plat_find_close(PlatFind f)
{
    if (f)
        FindClose((HANDLE)f);
}

uint32_t plat_current_dir(char *buf, uint32_t n) { return GetCurrentDirectoryA(n, buf); }
/* where the game's Dominion.ini lives: the per-user folder our installer makes
 * (%LOCALAPPDATA%\dominion-sog3\windows: no administrator rights needed), else the
 * Windows folder, as the original had it */
uint32_t plat_windows_dir(char *buf, uint32_t n)
{
    char dir[MAX_PATH];
    DWORD len = GetEnvironmentVariableA("LOCALAPPDATA", dir, MAX_PATH);
    if (len && len + sizeof "\\dominion-sog3\\windows" < MAX_PATH) {
        lstrcatA(dir, "\\dominion-sog3\\windows");
        DWORD a = GetFileAttributesA(dir);
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) {
            len = (DWORD)lstrlenA(dir);
            if (len + 1 > n)
                return len + 1;
            lstrcpyA(buf, dir);
            return len;
        }
    }
    return GetWindowsDirectoryA(buf, n);
}
uint32_t plat_getenv(const char *name, char *buf, uint32_t n) { return GetEnvironmentVariableA(name, buf, n); }
uint32_t plat_drive_type(const char *root) { return GetDriveTypeA(root); }

PlatMmio plat_mmio_open(char *path, uint32_t flags) { return (PlatMmio)mmioOpenA(path, NULL, flags); }
int32_t plat_mmio_read(PlatMmio f, void *buf, int32_t n) { return mmioRead((HMMIO)f, buf, n); }
int32_t plat_mmio_write(PlatMmio f, const void *buf, int32_t n) { return mmioWrite((HMMIO)f, buf, n); }
int32_t plat_mmio_seek(PlatMmio f, int32_t offset, int whence) { return mmioSeek((HMMIO)f, offset, whence); }
uint32_t plat_mmio_close(PlatMmio f) { return mmioClose((HMMIO)f, 0); }

uint32_t plat_mmio_rename(const char *from, const char *to) { return mmioRenameA(from, to, NULL, 2); }

/* a file without a folder is in the game's Windows folder (plat_windows_dir: the per-user
 * one when it exists); Windows' own functions would always look in C:\Windows */
static const char *ini_file(const char *file, char *out)
{
    for (const char *p = file; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':')
            return file;
    uint32_t len = plat_windows_dir(out, MAX_PATH);
    if (!len || len + 1 + (uint32_t)lstrlenA(file) >= MAX_PATH)
        return file;
    out[len] = '\\';
    lstrcpyA(out + len + 1, file);
    return out;
}

uint32_t plat_ini_int(const char *section, const char *key, int32_t def, const char *file)
{
    char path[MAX_PATH];
    return GetPrivateProfileIntA(section, key, def, ini_file(file, path));
}

uint32_t plat_ini_string(const char *section, const char *key, const char *def, char *buf, uint32_t n, const char *file)
{
    char path[MAX_PATH];
    return GetPrivateProfileStringA(section, key, def, buf, n, ini_file(file, path));
}

int plat_ini_write(const char *section, const char *key, const char *value, const char *file)
{
    char path[MAX_PATH];
    return WritePrivateProfileStringA(section, key, value, ini_file(file, path)) != 0;
}

int plat_reg_open(PlatKey root, const char *path, PlatKey *out) { return (int)RegOpenKeyA((HKEY)root, path, (HKEY *)out); }
int plat_reg_create(PlatKey root, const char *path, PlatKey *out)
{
    DWORD disp;
    return (int)RegCreateKeyExA((HKEY)root, path, 0, NULL, 0, KEY_ALL_ACCESS, NULL, (HKEY *)out, &disp);
}
int plat_reg_get(PlatKey k, const char *name, void *out, uint32_t *size)
{
    DWORD s = *size;
    LONG r = RegQueryValueExA((HKEY)k, name, NULL, NULL, out, &s);
    *size = s;
    return (int)r;
}
int plat_reg_set(PlatKey k, const char *name, uint32_t type, const void *data, uint32_t size)
{
    return (int)RegSetValueExA((HKEY)k, name, 0, type, data, size);
}
int plat_reg_delete_key(PlatKey k, const char *path) { return (int)RegDeleteKeyA((HKEY)k, path); }
int plat_reg_delete_value(PlatKey k, const char *name) { return (int)RegDeleteValueA((HKEY)k, name); }
void plat_reg_close(PlatKey k) { RegCloseKey((HKEY)k); }
