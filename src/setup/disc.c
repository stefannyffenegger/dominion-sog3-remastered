/* A game disc: an ISO 9660 image file, or a folder (the mounted disc, a drive, or a copy).
 * Files are found by their path, ignoring case; an image's names lose their ";1". An image's
 * long names come from its Joliet extension when it has one (the plain ISO 9660 names are
 * cut to 8.3: "D_MIS~16.SMK"). */
#include "disc.h"
#include <SDL3/SDL.h>
#include <string.h>

#define SECTOR 2048

struct Disc {
    char path[1024];
    SDL_IOStream *image; /* NULL: a folder */
    uint32_t root_lba, root_size;
    int joliet; /* names in UCS-2, big-endian */
    char label[33];
};

static int read_at(Disc *d, uint64_t at, void *buf, size_t n)
{
    return SDL_SeekIO(d->image, (Sint64)at, SDL_IO_SEEK_SET) >= 0 && SDL_ReadIO(d->image, buf, n) == n;
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static int same_name(const char *a, const char *b, size_t blen) /* b without its ";1" */
{
    size_t n = blen;
    for (size_t i = 0; i < blen; i++)
        if (b[i] == ';') {
            n = i;
            break;
        }
    if (n && b[n - 1] == '.') /* "NAME." for a name without an extension */
        n--;
    if (strlen(a) != n)
        return 0;
    for (size_t i = 0; i < n; i++)
        if (SDL_tolower((unsigned char)a[i]) != SDL_tolower((unsigned char)b[i]))
            return 0;
    return 1;
}

Disc *disc_open(const char *path)
{
    Disc *d = SDL_calloc(1, sizeof *d);
    if (!d)
        return NULL;
    SDL_strlcpy(d->path, path, sizeof d->path);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path, &info)) {
        SDL_free(d);
        return NULL;
    }
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        const char *base = path; /* a folder's label: its name (a mounted disc's is its label) */
        for (const char *p = path; *p; p++)
            if ((*p == '/' || *p == '\\') && p[1])
                base = p + 1;
        SDL_strlcpy(d->label, base, sizeof d->label);
        size_t n = strlen(d->label);
        while (n && (d->label[n - 1] == '/' || d->label[n - 1] == '\\' || d->label[n - 1] == ':'))
            d->label[--n] = 0;
        return d;
    }
    d->image = SDL_IOFromFile(path, "rb");
    uint8_t pvd[SECTOR];
    if (!d->image || !read_at(d, 16 * SECTOR, pvd, SECTOR) || pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5)) {
        if (d->image)
            SDL_CloseIO(d->image);
        SDL_free(d);
        return NULL;
    }
    memcpy(d->label, pvd + 40, 32);
    for (int i = 31; i >= 0 && d->label[i] == ' '; i--)
        d->label[i] = 0;
    d->root_lba = le32(pvd + 156 + 2);
    d->root_size = le32(pvd + 156 + 10);
    /* a Joliet descriptor (type 2, escape %/@, %/C or %/E): its tree has the long names */
    uint8_t vd[SECTOR];
    for (uint32_t s = 17; s < 32 && read_at(d, (uint64_t)s * SECTOR, vd, SECTOR) && vd[0] != 255; s++)
        if (vd[0] == 2 && !memcmp(vd + 1, "CD001", 5) && vd[88] == '%' && vd[89] == '/' &&
            (vd[90] == '@' || vd[90] == 'C' || vd[90] == 'E')) {
            d->root_lba = le32(vd + 156 + 2);
            d->root_size = le32(vd + 156 + 10);
            d->joliet = 1;
            break;
        }
    return d;
}

void disc_close(Disc *d)
{
    if (!d)
        return;
    if (d->image)
        SDL_CloseIO(d->image);
    SDL_free(d);
}

const char *disc_label(const Disc *d) { return d->label; }

/* ---- an image's directories ---- */

typedef struct {
    uint32_t lba, size;
    int dir;
} Entry;

/* calls fn for each entry of the directory at lba; stops when fn returns nonzero */
static int each_entry(Disc *d, uint32_t lba, uint32_t size, int (*fn)(void *ctx, const char *name, size_t len, Entry e),
                      void *ctx)
{
    uint8_t *buf = SDL_malloc(size);
    if (!buf || !read_at(d, (uint64_t)lba * SECTOR, buf, size)) {
        SDL_free(buf);
        return 0;
    }
    int r = 0;
    for (uint32_t at = 0; at < size && !r;) {
        uint8_t len = buf[at];
        if (!len) { /* the rest of this sector is empty */
            at = (at / SECTOR + 1) * SECTOR;
            continue;
        }
        if (at + len > size || len < 34)
            break;
        uint8_t nlen = buf[at + 32];
        const char *name = (const char *)buf + at + 33;
        Entry e = {le32(buf + at + 2), le32(buf + at + 10), (buf[at + 25] & 2) != 0};
        char wide[128];
        if (!(nlen == 1 && (name[0] == 0 || name[0] == 1))) { /* (not . and ..) */
            if (d->joliet) { /* UCS-2 big-endian: Latin-1 here ('?' for the rest) */
                size_t k = 0;
                for (size_t i = 0; i + 1 < nlen && k < sizeof wide - 1; i += 2) {
                    unsigned c = (unsigned)(uint8_t)name[i] << 8 | (uint8_t)name[i + 1];
                    wide[k++] = (char)(c < 256 ? c : '?');
                }
                name = wide;
                nlen = (uint8_t)k;
            }
            r = fn(ctx, name, nlen, e);
        }
        at += len;
    }
    SDL_free(buf);
    return r;
}

typedef struct {
    const char *want;
    Entry found;
    int ok;
} Find;

static int find_fn(void *ctx, const char *name, size_t len, Entry e)
{
    Find *f = ctx;
    if (!same_name(f->want, name, len))
        return 0;
    f->found = e;
    f->ok = 1;
    return 1;
}

/* the entry of an image's path ("CINE/EIDOSLOGO.SMK") */
static int image_find(Disc *d, const char *path, Entry *out)
{
    Entry cur = {d->root_lba, d->root_size, 1};
    char part[256];
    const char *p = path;
    while (*p) {
        while (*p == '/' || *p == '\\')
            p++;
        size_t n = 0;
        while (p[n] && p[n] != '/' && p[n] != '\\')
            n++;
        if (!n)
            break;
        if (n >= sizeof part || !cur.dir)
            return 0;
        memcpy(part, p, n);
        part[n] = 0;
        Find f = {part, {0, 0, 0}, 0};
        each_entry(d, cur.lba, cur.size, find_fn, &f);
        if (!f.ok)
            return 0;
        cur = f.found;
        p += n;
    }
    *out = cur;
    return 1;
}

/* a folder's file, ignoring case: its real path */
static int folder_find(Disc *d, const char *path, char *out, size_t n)
{
    char cur[2048];
    SDL_strlcpy(cur, d->path, sizeof cur);
    const char *p = path;
    while (*p) {
        while (*p == '/' || *p == '\\')
            p++;
        size_t len = 0;
        while (p[len] && p[len] != '/' && p[len] != '\\')
            len++;
        if (!len)
            break;
        char part[256];
        if (len >= sizeof part)
            return 0;
        memcpy(part, p, len);
        part[len] = 0;
        int count = 0;
        char **names = SDL_GlobDirectory(cur, part, SDL_GLOB_CASEINSENSITIVE, &count);
        if (!names || !count) {
            SDL_free(names);
            return 0;
        }
        size_t at = strlen(cur);
        SDL_snprintf(cur + at, sizeof cur - at, "%s%s", at && cur[at - 1] != '/' && cur[at - 1] != '\\' ? "/" : "", names[0]);
        SDL_free(names);
        p += len;
    }
    SDL_strlcpy(out, cur, n);
    return 1;
}

int disc_has(Disc *d, const char *path)
{
    Entry e;
    char real[2048];
    return d->image ? image_find(d, path, &e) && !e.dir : folder_find(d, path, real, sizeof real);
}

void *disc_read(Disc *d, const char *path, size_t *size)
{
    if (!d->image) {
        char real[2048];
        return folder_find(d, path, real, sizeof real) ? SDL_LoadFile(real, size) : NULL;
    }
    Entry e;
    if (!image_find(d, path, &e) || e.dir)
        return NULL;
    uint8_t *buf = SDL_malloc(e.size ? e.size : 1);
    if (!buf || !read_at(d, (uint64_t)e.lba * SECTOR, buf, e.size)) {
        SDL_free(buf);
        return NULL;
    }
    *size = e.size;
    return buf;
}

int disc_copy(Disc *d, const char *path, const char *dst)
{
    size_t size = 0;
    void *data = disc_read(d, path, &size);
    if (!data)
        return 0;
    int ok = SDL_SaveFile(dst, data, size);
    SDL_free(data);
    return ok;
}

typedef struct {
    const char *pattern;
    void (*fn)(void *ctx, const char *name);
    void *ctx;
} List;

/* the pattern's wildcard "*.ext" against a name (without ";1"), ignoring case */
static int ext_match(const char *pattern, const char *name, size_t len)
{
    char n[256];
    size_t k = 0;
    for (; k < len && k < sizeof n - 1 && name[k] != ';'; k++)
        n[k] = name[k];
    n[k] = 0;
    const char *ext = strchr(pattern, '.');
    if (!ext || pattern[0] != '*')
        return same_name(pattern, name, len);
    size_t el = strlen(ext);
    return k >= el && !SDL_strcasecmp(n + k - el, ext);
}

static int list_fn(void *ctx, const char *name, size_t len, Entry e)
{
    List *l = ctx;
    if (e.dir || !ext_match(l->pattern, name, len))
        return 0;
    char n[256];
    size_t k = 0;
    for (; k < len && k < sizeof n - 1 && name[k] != ';'; k++)
        n[k] = name[k];
    n[k] = 0;
    l->fn(l->ctx, n);
    return 0;
}

int disc_list(Disc *d, const char *dir, const char *pattern, void (*fn)(void *ctx, const char *name), void *ctx)
{
    if (d->image) {
        Entry e;
        if (!image_find(d, dir, &e) || !e.dir)
            return 0;
        List l = {pattern, fn, ctx};
        each_entry(d, e.lba, e.size, list_fn, &l);
        return 1;
    }
    char real[2048];
    if (!folder_find(d, dir, real, sizeof real))
        return 0;
    int count = 0;
    char **names = SDL_GlobDirectory(real, pattern, SDL_GLOB_CASEINSENSITIVE, &count);
    for (int i = 0; names && i < count; i++)
        fn(ctx, names[i]);
    SDL_free(names);
    return 1;
}
