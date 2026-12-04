/* The platform layer on POSIX: files, paths, directory search, the environment and mmio
 * (../platform.h). The .ini files are ../ini.c, the registry plat_registry.c.
 *
 * The game's paths are Windows paths. They become real ones here, the way Wine does it:
 *   relative paths stay relative (the game folder is the current directory);
 *   Z:\ is the root of the file system, so every real path has a Windows form: module
 *     paths and the current directory are given that way;
 *   C:\ is the user's folder for the game's settings (C:\WINDOWS holds Dominion.ini), by
 *     default ~/.local/share/dominion-sog3, or $DOMINION_C_DRIVE;
 *   the CD drive is $DOMINION_CD_DRIVE (a letter, D by default) at $DOMINION_CD, if set.
 * Each part of a path is found ignoring case, as on Windows. */
#include "../platform.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define PATH_MAX_REAL 4096

/* ---- where things are ---- */

/* the game folder: $DOMINION_GAME_DIR, or the program's own folder */
static const char *game_dir(void)
{
    static char dir[PATH_MAX_REAL];
    if (!dir[0]) {
        const char *e = getenv("DOMINION_GAME_DIR");
        if (e && *e && realpath(e, dir))
            return dir;
        ssize_t n = readlink("/proc/self/exe", dir, sizeof dir - 1);
        if (n <= 0)
            n = 0;
        dir[n] = 0;
        char *slash = strrchr(dir, '/');
        if (slash)
            *(slash == dir ? slash + 1 : slash) = 0;
        if (!dir[0])
            strcpy(dir, ".");
    }
    return dir;
}

static void make_dirs(const char *path) /* mkdir -p */
{
    char p[PATH_MAX_REAL + 32];
    snprintf(p, sizeof p, "%s", path);
    for (char *q = p + 1; *q; q++)
        if (*q == '/') {
            *q = 0;
            mkdir(p, 0755);
            *q = '/';
        }
    mkdir(p, 0755);
}

/* drive C: the settings folder, made on first use with its windows folder */
static const char *c_drive(void)
{
    static char dir[PATH_MAX_REAL];
    if (!dir[0]) {
        const char *e = getenv("DOMINION_C_DRIVE");
        const char *data = getenv("XDG_DATA_HOME");
        const char *home = getenv("HOME");
        if (e && *e)
            snprintf(dir, sizeof dir, "%s", e);
        else if (data && *data)
            snprintf(dir, sizeof dir, "%s/dominion-sog3", data);
        else
            snprintf(dir, sizeof dir, "%s/.local/share/dominion-sog3", home ? home : ".");
        char w[PATH_MAX_REAL + 16];
        snprintf(w, sizeof w, "%s/windows", dir);
        make_dirs(w);
    }
    return dir;
}

static char cd_letter(void)
{
    const char *l = getenv("DOMINION_CD_DRIVE");
    return (char)(l && *l ? (*l & ~0x20) : 'D');
}

/* the real folder of a drive letter, or NULL */
static const char *drive_root(char letter)
{
    letter = (char)(letter & ~0x20);
    if (letter == 'Z')
        return "";
    if (letter == 'C')
        return c_drive();
    const char *cd = getenv("DOMINION_CD");
    if (letter == cd_letter() && cd && *cd)
        return cd;
    return NULL;
}

/* a real absolute path in Windows form: Z:\ and backslashes */
static uint32_t windows_form(const char *real, char *buf, uint32_t n)
{
    char tmp[PATH_MAX_REAL + 4];
    snprintf(tmp, sizeof tmp, "Z:%s", real);
    for (char *p = tmp; *p; p++)
        if (*p == '/')
            *p = '\\';
    uint32_t len = (uint32_t)strlen(tmp);
    if (len + 1 > n)
        return len + 1; /* as Windows: the size needed */
    memcpy(buf, tmp, len + 1);
    return len;
}

uint32_t plat_game_path(const char *file, char *buf, uint32_t n) /* (plat_thread.c) */
{
    char real[PATH_MAX_REAL];
    snprintf(real, sizeof real, "%s/%s", game_dir(), file);
    return windows_form(real, buf, n);
}

/* ---- Windows paths to real ones ---- */

/* the entry of `dir` named `name` ignoring case, into out (the name as it is on disk); 0 if
 * there is none */
static int find_entry(const char *dir, const char *name, char *out, size_t n)
{
    char probe[PATH_MAX_REAL];
    struct stat st;
    snprintf(probe, sizeof probe, "%s/%s", *dir ? dir : "", name);
    if (!lstat(probe, &st)) { /* the exact name (the usual case) */
        snprintf(out, n, "%s", name);
        return 1;
    }
    DIR *d = opendir(*dir ? dir : "/");
    if (!d)
        return 0;
    struct dirent *e;
    int found = 0;
    while ((e = readdir(d)))
        if (!strcasecmp(e->d_name, name)) {
            snprintf(out, n, "%s", e->d_name);
            found = 1;
            break;
        }
    closedir(d);
    return found;
}

/* `path` as a real path into out. Every folder must exist (found ignoring case); the last
 * part is taken as it is on disk if it exists, else as given (a file to create). 0 if the
 * path can't be (no such drive, a folder missing). */
static int real_path(const char *path, char *out, size_t n)
{
    char base[PATH_MAX_REAL];
    const char *rest = path;
    if (!path || !*path)
        return 0;
    if (path[0] == '/') { /* already a real path */
        base[0] = 0;
    } else if (((path[0] | 0x20) >= 'a' && (path[0] | 0x20) <= 'z') && path[1] == ':') {
        const char *root = drive_root(path[0]);
        if (!root)
            return 0;
        snprintf(base, sizeof base, "%s", root);
        rest = path + 2;
    } else if ((path[0] == '\\' && path[1] == '\\')) {
        return 0; /* network paths */
    } else if (path[0] == '\\') {
        base[0] = 0; /* the current drive's root: Z: */
    } else if (!getcwd(base, sizeof base)) {
        return 0;
    }

    /* the parts, with "." and ".." taken away as Windows does (by the text) */
    char parts[64][256];
    int count = 0;
    const char *p = rest;
    while (*p) {
        while (*p == '\\' || *p == '/')
            p++;
        const char *s = p;
        while (*p && *p != '\\' && *p != '/')
            p++;
        size_t len = (size_t)(p - s);
        if (!len || (len == 1 && s[0] == '.'))
            continue;
        if (len == 2 && s[0] == '.' && s[1] == '.') {
            if (count)
                count--;
            else if (path[0] != '/' && rest == path) { /* above the current directory */
                char *slash = strrchr(base, '/');
                if (slash)
                    *slash = 0;
            }
            continue;
        }
        if (count == 64 || len >= sizeof parts[0])
            return 0;
        memcpy(parts[count], s, len);
        parts[count][len] = 0;
        /* Windows ignores dots and blanks at the end of a name */
        while (len > 1 && (parts[count][len - 1] == '.' || parts[count][len - 1] == ' ') &&
               strcmp(parts[count], ".."))
            parts[count][--len] = 0;
        count++;
    }

    size_t at = strlen(base);
    if (at >= n)
        return 0;
    memcpy(out, base, at + 1);
    for (int i = 0; i < count; i++) {
        char name[256];
        if (!find_entry(out, parts[i], name, sizeof name)) {
            if (i < count - 1)
                return 0; /* a folder that isn't there */
            snprintf(name, sizeof name, "%s", parts[i]);
        }
        size_t len = strlen(name);
        if (at + 1 + len + 1 > n)
            return 0;
        out[at++] = '/';
        memcpy(out + at, name, len + 1);
        at += len;
    }
    if (!at) {
        out[0] = '/';
        out[1] = 0;
    }
    return 1;
}

/* ---- files: a descriptor (+1, so that 0 stays "none") ---- */

static int FD(PlatFile f) { return f ? (int)(intptr_t)f - 1 : -1; }

PlatFile plat_file_open(const char *path, uint32_t access, int how)
{
    char real[PATH_MAX_REAL];
    if (!real_path(path, real, sizeof real))
        return NULL;
    int flags = (access & PLAT_READ) && (access & PLAT_WRITE) ? O_RDWR : access & PLAT_WRITE ? O_WRONLY : O_RDONLY;
    static const int create[] = {0, O_CREAT | O_TRUNC, O_CREAT | O_EXCL, O_CREAT};
    if (how < 0 || how > 3)
        return NULL;
    flags |= create[how] | O_CLOEXEC;
    struct stat st;
    if (!stat(real, &st) && S_ISDIR(st.st_mode))
        return NULL; /* (CreateFile doesn't open folders) */
    int fd = open(real, flags, 0644);
    return fd < 0 ? NULL : (PlatFile)(intptr_t)(fd + 1);
}

int plat_file_read(PlatFile f, void *buf, uint32_t n, uint32_t *done)
{
    uint32_t got = 0;
    int ok = 1;
    while (got < n) {
        ssize_t r = read(FD(f), (char *)buf + got, n - got);
        if (r < 0 && errno == EINTR)
            continue;
        if (r < 0)
            ok = 0;
        if (r <= 0)
            break;
        got += (uint32_t)r;
    }
    if (done)
        *done = got;
    return ok;
}

int plat_file_write(PlatFile f, const void *buf, uint32_t n, uint32_t *done)
{
    uint32_t put = 0;
    int ok = 1;
    while (put < n) {
        ssize_t r = write(FD(f), (const char *)buf + put, n - put);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0) {
            ok = 0;
            break;
        }
        put += (uint32_t)r;
    }
    if (done)
        *done = put;
    return ok;
}

uint32_t plat_file_seek(PlatFile f, int32_t offset, int whence)
{
    off_t r = lseek(FD(f), offset, whence == PLAT_SEEK_SET ? SEEK_SET : whence == PLAT_SEEK_CUR ? SEEK_CUR : SEEK_END);
    return r < 0 || r > 0xfffffffeLL ? 0xffffffffu : (uint32_t)r;
}

uint32_t plat_file_size(PlatFile f)
{
    struct stat st;
    return fstat(FD(f), &st) ? 0xffffffffu : (uint32_t)st.st_size;
}

/* FILETIME: 100 ns units since 1601 */
static PlatFileTime file_time(struct timespec t)
{
    uint64_t v = ((uint64_t)t.tv_sec + 11644473600ull) * 10000000u + (uint64_t)t.tv_nsec / 100u;
    PlatFileTime r = {(uint32_t)v, (uint32_t)(v >> 32)};
    return r;
}

static struct timespec unix_time(const PlatFileTime *t)
{
    uint64_t v = (uint64_t)t->high << 32 | t->low;
    struct timespec r;
    r.tv_sec = (time_t)(v / 10000000u) - (time_t)11644473600ll;
    r.tv_nsec = (long)(v % 10000000u) * 100;
    return r;
}

int plat_file_times(PlatFile f, PlatFileTime *c, PlatFileTime *a, PlatFileTime *w)
{
    struct stat st;
    if (fstat(FD(f), &st))
        return 0;
    if (c)
        *c = file_time(st.st_mtim); /* (no creation time: the last change, as Wine gives it) */
    if (a)
        *a = file_time(st.st_atim);
    if (w)
        *w = file_time(st.st_mtim);
    return 1;
}

int plat_file_set_times(PlatFile f, const PlatFileTime *c, const PlatFileTime *a, const PlatFileTime *w)
{
    (void)c;
    struct timespec ts[2];
    ts[0] = a ? unix_time(a) : (struct timespec){0, UTIME_OMIT};
    ts[1] = w ? unix_time(w) : (struct timespec){0, UTIME_OMIT};
    return futimens(FD(f), ts) == 0;
}

void plat_file_close(PlatFile f)
{
    if (f)
        close(FD(f));
}

/* the views' sizes, for unmapping */
typedef struct View {
    const void *p;
    size_t size;
    struct View *next;
} View;
static View *g_views;
static pthread_mutex_t g_view_lock = PTHREAD_MUTEX_INITIALIZER;

const void *plat_file_map(PlatFile f)
{
    struct stat st;
    if (fstat(FD(f), &st) || !st.st_size)
        return NULL; /* (an empty file can't be mapped on Windows either) */
    void *p = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, FD(f), 0);
    if (p == MAP_FAILED)
        return NULL;
    View *v = malloc(sizeof *v);
    if (!v) {
        munmap(p, (size_t)st.st_size);
        return NULL;
    }
    v->p = p;
    v->size = (size_t)st.st_size;
    pthread_mutex_lock(&g_view_lock);
    v->next = g_views;
    g_views = v;
    pthread_mutex_unlock(&g_view_lock);
    return p;
}

void plat_file_unmap(const void *view)
{
    pthread_mutex_lock(&g_view_lock);
    for (View **q = &g_views; *q; q = &(*q)->next)
        if ((*q)->p == view) {
            View *v = *q;
            *q = v->next;
            munmap((void *)v->p, v->size);
            free(v);
            break;
        }
    pthread_mutex_unlock(&g_view_lock);
}

/* attributes as Wine gives them: a folder, or an archive file; read-only without the
 * write permission */
static uint32_t attributes_of(const char *real, struct stat *st)
{
    uint32_t a = S_ISDIR(st->st_mode) ? PLAT_ATTR_DIRECTORY : 0x20 /* FILE_ATTRIBUTE_ARCHIVE */;
    if (!(st->st_mode & S_IWUSR) || access(real, W_OK))
        a |= PLAT_ATTR_READONLY;
    return a;
}

uint32_t plat_file_attributes(const char *path)
{
    char real[PATH_MAX_REAL];
    struct stat st;
    if (!real_path(path, real, sizeof real) || stat(real, &st))
        return PLAT_ATTR_NONE;
    return attributes_of(real, &st);
}

int plat_file_set_attributes(const char *path, uint32_t attributes)
{
    char real[PATH_MAX_REAL];
    struct stat st;
    if (!real_path(path, real, sizeof real) || stat(real, &st))
        return 0;
    mode_t m = st.st_mode & 07777;
    m = attributes & PLAT_ATTR_READONLY ? m & ~(mode_t)0222 : m | S_IWUSR;
    return chmod(real, m) == 0;
}

int plat_file_delete(const char *path)
{
    char real[PATH_MAX_REAL];
    struct stat st;
    if (!real_path(path, real, sizeof real) || lstat(real, &st) || S_ISDIR(st.st_mode))
        return 0;
    return unlink(real) == 0;
}

/* ---- finding files: all matches at once, in the order NTFS lists them (by name,
 * ignoring case) ---- */

struct PlatFind {
    int count, next;
    PlatFindData *items;
};

/* Windows' wildcards, ignoring case: * any run, ? one character. "*.*" is everything, and
 * a final ".*" also matches a name without an extension */
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c | 0x20 : c; }

static int wild_match(const char *pat, const char *name)
{
    if (!strcmp(pat, "*.*"))
        return 1;
    for (; *pat; pat++, name++) {
        if (*pat == '*') {
            for (const char *n = name;; n++) {
                if (wild_match(pat + 1, n))
                    return 1;
                if (!*n)
                    return 0;
            }
        }
        if (!*name)
            return !strcmp(pat, ".*");
        if (*pat != '?' && lower((uint8_t)*pat) != lower((uint8_t)*name))
            return 0;
    }
    return !*name;
}

static int by_name(const void *a, const void *b)
{
    return strcasecmp(((const PlatFindData *)a)->name, ((const PlatFindData *)b)->name);
}

PlatFind plat_find_first(const char *pattern, PlatFindData *d)
{
    char dir_path[PATH_MAX_REAL], real[PATH_MAX_REAL];
    const char *pat = pattern;
    for (const char *p = pattern; *p; p++)
        if (*p == '\\' || *p == '/' || (*p == ':' && p == pattern + 1))
            pat = p + 1;
    size_t dlen = (size_t)(pat - pattern);
    if (dlen >= sizeof dir_path || !*pat)
        return NULL;
    memcpy(dir_path, pattern, dlen);
    dir_path[dlen] = 0;
    if (!dlen)
        strcpy(dir_path, ".");
    else if (dlen == 2 && dir_path[1] == ':')
        strcat(dir_path, "\\");
    if (!real_path(dir_path, real, sizeof real))
        return NULL;
    DIR *dir = opendir(real);
    if (!dir)
        return NULL;
    PlatFind f = calloc(1, sizeof *f);
    int cap = 0;
    struct dirent *e;
    while (f && (e = readdir(dir))) {
        if (!wild_match(pat, e->d_name))
            continue;
        if (strlen(e->d_name) >= sizeof f->items[0].name)
            continue;
        char full[PATH_MAX_REAL + 260];
        struct stat st;
        snprintf(full, sizeof full, "%s/%s", real, e->d_name);
        if (stat(full, &st))
            continue;
        if (f->count == cap) {
            cap = cap ? cap * 2 : 64;
            PlatFindData *items = realloc(f->items, (size_t)cap * sizeof *items);
            if (!items)
                break;
            f->items = items;
        }
        PlatFindData *it = &f->items[f->count++];
        it->attributes = attributes_of(full, &st);
        it->size = S_ISDIR(st.st_mode) ? 0 : (uint32_t)st.st_size;
        strcpy(it->name, e->d_name);
    }
    closedir(dir);
    if (!f || !f->count) {
        if (f)
            free(f->items);
        free(f);
        return NULL;
    }
    qsort(f->items, (size_t)f->count, sizeof *f->items, by_name);
    *d = f->items[f->next++];
    return f;
}

int plat_find_next(PlatFind f, PlatFindData *d)
{
    if (!f || f->next >= f->count)
        return 0;
    *d = f->items[f->next++];
    return 1;
}

void plat_find_close(PlatFind f)
{
    if (f) {
        free(f->items);
        free(f);
    }
}

/* ---- folders, the environment, drives ---- */

uint32_t plat_current_dir(char *buf, uint32_t n)
{
    char real[PATH_MAX_REAL];
    if (!getcwd(real, sizeof real))
        return 0;
    return windows_form(real, buf, n);
}

uint32_t plat_windows_dir(char *buf, uint32_t n)
{
    c_drive(); /* (makes it) */
    const char *w = "C:\\windows"; /* (as Wine names it) */
    uint32_t len = (uint32_t)strlen(w);
    if (len + 1 > n)
        return len + 1;
    memcpy(buf, w, len + 1);
    return len;
}

uint32_t plat_getenv(const char *name, char *buf, uint32_t n)
{
    const char *v = getenv(name);
    if (!v)
        return 0;
    uint32_t len = (uint32_t)strlen(v);
    if (len + 1 > n)
        return len + 1; /* as Windows: the size needed, nothing copied */
    memcpy(buf, v, len + 1);
    return len;
}

/* GetDriveType: 3 a fixed disk, 5 a CD, 1 no such drive */
uint32_t plat_drive_type(const char *root)
{
    if (!root)
        return 3;
    if (!root[0] || root[1] != ':')
        return 1;
    char letter = (char)(root[0] & ~0x20);
    if (!drive_root(letter))
        return 1;
    return letter == cd_letter() ? PLAT_DRIVE_CDROM : 3;
}

/* ---- mmio: files read and written through a buffer (the modules use no chunks) ---- */

int plat_module_linked(const char *name); /* plat_thread.c */

struct PlatMmio {
    PlatFile f;
};

/* GetFullPathName: the path made absolute, in place (MMIO_PARSE) */
static int full_path(char *path)
{
    char real[PATH_MAX_REAL], win[PATH_MAX_REAL];
    if (((path[0] | 0x20) >= 'a' && (path[0] | 0x20) <= 'z') && path[1] == ':')
        return 1; /* already absolute */
    if (!real_path(path, real, sizeof real) || windows_form(real, win, 128) >= 128)
        return 0;
    strcpy(path, win); /* (the caller's buffer holds 128, MMIO's limit) */
    return 1;
}

PlatMmio plat_mmio_open(char *path, uint32_t flags)
{
    if (flags & PLAT_MMIO_PARSE)
        return full_path(path) ? (PlatMmio)1 : NULL;
    if (flags & PLAT_MMIO_DELETE)
        return plat_file_delete(path) ? (PlatMmio)1 : NULL;
    if (flags & PLAT_MMIO_EXIST) /* (a module linked into the program is there too) */
        return plat_file_attributes(path) != PLAT_ATTR_NONE || plat_module_linked(path) ? (PlatMmio)1 : NULL;
    uint32_t mode = flags & 3;
    uint32_t access = mode == PLAT_MMIO_WRITE ? PLAT_WRITE : mode == PLAT_MMIO_READWRITE ? PLAT_READ | PLAT_WRITE : PLAT_READ;
    PlatFile f = plat_file_open(path, access | PLAT_SHARE_READ, flags & PLAT_MMIO_CREATE ? PLAT_CREATE_ALWAYS : PLAT_OPEN_EXISTING);
    if (!f)
        return NULL;
    PlatMmio m = malloc(sizeof *m);
    if (!m) {
        plat_file_close(f);
        return NULL;
    }
    m->f = f;
    return m;
}

int32_t plat_mmio_read(PlatMmio m, void *buf, int32_t n)
{
    uint32_t done;
    if (n < 0 || !plat_file_read(m->f, buf, (uint32_t)n, &done))
        return -1;
    return (int32_t)done;
}

int32_t plat_mmio_write(PlatMmio m, const void *buf, int32_t n)
{
    uint32_t done;
    if (n < 0 || !plat_file_write(m->f, buf, (uint32_t)n, &done))
        return -1;
    return (int32_t)done;
}

int32_t plat_mmio_seek(PlatMmio m, int32_t offset, int whence)
{
    uint32_t r = plat_file_seek(m->f, offset, whence);
    return r == 0xffffffffu ? -1 : (int32_t)r;
}

uint32_t plat_mmio_close(PlatMmio m)
{
    if (m) {
        plat_file_close(m->f);
        free(m);
    }
    return 0;
}

uint32_t plat_mmio_rename(const char *from, const char *to)
{
    char a[PATH_MAX_REAL], b[PATH_MAX_REAL];
    struct stat st;
    if (!real_path(from, a, sizeof a) || !real_path(to, b, sizeof b) || stat(a, &st))
        return 257; /* MMIOERR_FILENOTFOUND */
    if (!lstat(b, &st))
        return 266; /* (Windows doesn't replace an existing file) */
    return rename(a, b) ? 257 : 0;
}
