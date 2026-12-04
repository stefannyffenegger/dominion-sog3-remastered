/* The game's InstallShield 5 cabinet (SETUP/DATA1.CAB, one volume): its files, stored or
 * compressed as chunks of raw deflate, each with its 16-bit length before it.
 * (tools/is5x.py is the same in Python.) */
#include "cab.h"
#include "inflate.h"
#include <SDL3/SDL.h>
#include <string.h>

static uint32_t u32(const uint8_t *d, size_t at) { return (uint32_t)d[at] | (uint32_t)d[at + 1] << 8 | (uint32_t)d[at + 2] << 16 | (uint32_t)d[at + 3] << 24; }
static uint16_t u16(const uint8_t *d, size_t at) { return (uint16_t)(d[at] | d[at + 1] << 8); }

/* a 0-terminated string in the cabinet, or NULL past its end */
static const char *cstr(const uint8_t *d, size_t size, size_t at)
{
    if (at >= size || !memchr(d + at, 0, size - at))
        return NULL;
    return (const char *)d + at;
}

/* makes the folders of a file's path */
static void make_parents(const char *path)
{
    char p[2048];
    SDL_strlcpy(p, path, sizeof p);
    for (char *q = p + 1; *q; q++)
        if (*q == '/') {
            *q = 0;
            SDL_CreateDirectory(p);
            *q = '/';
        }
}

int cab_extract(const uint8_t *d, size_t size, const char *out, int (*skip)(const char *path), int *files)
{
    *files = 0;
    if (size < 0x40 || u32(d, 0) != 0x28635349) /* "ISc(" */
        return 0;
    size_t cdo = u32(d, 12);
    size_t p = cdo + 0xc;
    if (p + 0x24 > size)
        return 0;
    size_t fto = u32(d, p);
    p += 8 + 4 + 4;
    uint32_t dir_count = u32(d, p);
    p += 4 + 8;
    uint32_t file_count = u32(d, p);
    size_t base = cdo + fto;
    if (base + 4 * ((size_t)dir_count + file_count) > size)
        return 0;
    for (uint32_t i = 0; i < file_count; i++) {
        size_t q = base + u32(d, base + 4 * (dir_count + i));
        if (q + 0x30 > size)
            return 0;
        uint32_t name_off = u32(d, q);
        uint16_t diri = u16(d, q + 4), flags = u16(d, q + 8);
        uint32_t expanded = u32(d, q + 10), compressed = u32(d, q + 14), data_off = u32(d, q + 18 + 0x14);
        const char *name = cstr(d, size, base + name_off);
        if (!name || !*name || (flags & 8))
            continue;
        const char *dir = diri < dir_count ? cstr(d, size, base + u32(d, base + 4 * diri)) : "";
        char rel[1024], dst[2048];
        SDL_snprintf(rel, sizeof rel, "%s%s%s", dir ? dir : "", dir && *dir ? "/" : "", name);
        for (char *c = rel; *c; c++)
            if (*c == '\\')
                *c = '/';
        const char *r = rel;
        while (*r == '/')
            r++;
        if (skip && skip(r))
            continue;
        uint8_t *data = SDL_malloc(expanded ? expanded : 1);
        if (!data)
            return 0;
        size_t got = 0;
        if (flags & 4) { /* chunks of raw deflate */
            size_t at = data_off, end = (size_t)data_off + compressed;
            if (end > size) {
                SDL_free(data);
                return 0;
            }
            while (at + 2 <= end) {
                size_t n = u16(d, at);
                at += 2;
                int ok = 0;
                if (at + n > end)
                    break;
                got += inflate_raw(d + at, n, data + got, expanded - got, &ok);
                if (!ok)
                    break;
                at += n;
            }
        } else if ((size_t)data_off + expanded <= size) {
            memcpy(data, d + data_off, expanded);
            got = expanded;
        }
        if (got != expanded) {
            SDL_Log("cab: %s: %lu of %u bytes", r, (unsigned long)got, (unsigned)expanded);
            SDL_free(data);
            return 0;
        }
        SDL_snprintf(dst, sizeof dst, "%s/%s", out, r);
        make_parents(dst);
        int ok = SDL_SaveFile(dst, data, expanded);
        SDL_free(data);
        if (!ok)
            return 0;
        (*files)++;
    }
    return 1;
}
