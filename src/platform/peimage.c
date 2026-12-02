/* Mapping the original DLLs as data (../platform.h), the same on every system: what
 * Windows' LoadLibraryEx(DONT_RESOLVE_DLL_REFERENCES) did for us before. The headers and
 * sections go to the preferred base if it is free (else anywhere, relocated), each section
 * with the protection Windows gives it, except that code is only readable: none of it
 * runs. Imports are not resolved and no entry point is called. */
#include "platform.h"

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static void copy(uint8_t *d, const uint8_t *s, uint32_t n)
{
    while (n--)
        *d++ = *s++;
}

/* the mapped images, for plat_module_path */
#define MAX_IMAGES 8
static struct {
    const uint8_t *base;
    char path[260];
} g_images[MAX_IMAGES];

uint32_t plat_image_path(const void *module, char *buf, uint32_t n) /* (used by plat_module_path) */
{
    for (int i = 0; i < MAX_IMAGES; i++)
        if (g_images[i].base && g_images[i].base == module) {
            uint32_t len = 0;
            while (g_images[i].path[len] && len + 1 < n) {
                buf[len] = g_images[i].path[len];
                len++;
            }
            if (n)
                buf[len] = 0;
            return len;
        }
    return 0;
}

/* nt: the PE header; the optional header follows at nt + 24 */
#define OPT(nt) ((nt) + 24)
#define DATA_DIR(nt, i) (OPT(nt) + 96 + (i) * 8)
#define DIR_RESOURCE 2
#define DIR_RELOC 5

static const uint8_t *nt_header(const uint8_t *image)
{
    if (u16(image) != 0x5a4d)
        return NULL;
    const uint8_t *nt = image + u32(image + 0x3c);
    if (u32(nt) != 0x4550 || u16(nt + 4) != 0x14c || u16(OPT(nt)) != 0x10b)
        return NULL;
    return nt;
}

static void add_delta(uint8_t *site, void *ctx)
{
    uint32_t v = u32(site) + *(uint32_t *)ctx;
    site[0] = (uint8_t)v, site[1] = (uint8_t)(v >> 8), site[2] = (uint8_t)(v >> 16), site[3] = (uint8_t)(v >> 24);
}

static void protect(const uint8_t *image, int all_writable)
{
    const uint8_t *nt = nt_header(image);
    if (!nt)
        return;
    uint8_t *base = (uint8_t *)image;
    plat_mem_protect(base, u32(OPT(nt) + 60), PLAT_MEM_READ | (all_writable ? PLAT_MEM_WRITE : 0));
    const uint8_t *sec = OPT(nt) + u16(nt + 20);
    for (int i = 0; i < u16(nt + 6); i++) {
        const uint8_t *s = sec + i * 40;
        uint32_t vsize = u32(s + 8), rva = u32(s + 12), flags = u32(s + 36);
        plat_mem_protect(base + rva, vsize ? vsize : u32(s + 16),
                         PLAT_MEM_READ | (all_writable || flags & 0x80000000u ? PLAT_MEM_WRITE : 0));
    }
}

/* the protections Windows' loader sets, except that code is only readable */
void plat_image_protect(const uint8_t *image) { protect(image, 0); }
void plat_image_unprotect(const uint8_t *image) { protect(image, 1); }

uint8_t *plat_image_section(const uint8_t *image, const char *name, uint32_t *size)
{
    const uint8_t *nt = nt_header(image);
    const uint8_t *sec = nt ? OPT(nt) + u16(nt + 20) : NULL;
    for (int i = 0; nt && i < u16(nt + 6); i++) {
        const uint8_t *s = sec + i * 40;
        int k = 0;
        while (k < 8 && name[k] && s[k] == (uint8_t)name[k])
            k++;
        if (k == 8 || (!name[k] && !s[k])) {
            *size = u32(s + 8);
            return (uint8_t *)image + u32(s + 12);
        }
    }
    *size = 0;
    return NULL;
}

void plat_image_relocations(const uint8_t *image, void (*fn)(uint8_t *site, void *ctx), void *ctx)
{
    const uint8_t *nt = nt_header(image);
    if (!nt)
        return;
    const uint8_t *p = image + u32(DATA_DIR(nt, DIR_RELOC)), *end = p + u32(DATA_DIR(nt, DIR_RELOC) + 4);
    while (p + 8 <= end) {
        uint32_t page = u32(p), block = u32(p + 4);
        if (block < 8)
            break;
        for (uint32_t i = 8; i + 2 <= block; i += 2)
            if (u16(p + i) >> 12 == 3)
                fn((uint8_t *)image + page + (u16(p + i) & 0xfff), ctx);
        p += block;
    }
}

uint8_t *plat_image_map(const char *path)
{
    PlatFile f = plat_file_open(path, PLAT_READ | PLAT_SHARE_READ, PLAT_OPEN_EXISTING);
    if (!f)
        return NULL;
    uint32_t size = plat_file_size(f), got = 0;
    uint8_t *file = size && size != 0xffffffffu ? plat_mem_alloc_at(NULL, size) : NULL;
    int ok = file && plat_file_read(f, file, size, &got) && got == size;
    plat_file_close(f);
    const uint8_t *nt = ok && size >= 0x40 && u32(file + 0x3c) + 0xf8 <= size ? nt_header(file) : NULL;
    if (!nt) {
        plat_mem_free(file);
        return NULL;
    }
    uint32_t want = u32(OPT(nt) + 28), image_size = u32(OPT(nt) + 56), headers = u32(OPT(nt) + 60);
    uint8_t *base = plat_mem_alloc_at((void *)(uintptr_t)want, image_size);
    if (!base)
        base = plat_mem_alloc_at(NULL, image_size);
    if (!base) {
        plat_mem_free(file);
        return NULL;
    }
    copy(base, file, headers < size ? headers : size);
    uint16_t sections = u16(nt + 6);
    const uint8_t *sec = OPT(nt) + u16(nt + 20);
    for (int i = 0; i < sections; i++) {
        const uint8_t *s = sec + i * 40;
        uint32_t vsize = u32(s + 8), rva = u32(s + 12), raw = u32(s + 16), at = u32(s + 20);
        uint32_t page = (vsize + 0xfff) & ~0xfffu; /* Windows maps whole pages of the file */
        uint32_t n = raw < page || !vsize ? raw : page;
        if (at < size && n)
            copy(base + rva, file + at, n <= size - at ? n : size - at);
    }
    plat_mem_free(file);
    if ((uintptr_t)base != want) {
        uint32_t delta = (uint32_t)(uintptr_t)base - want;
        plat_image_relocations(base, add_delta, &delta);
    }
    plat_image_protect(base);
    for (int i = 0; i < MAX_IMAGES; i++)
        if (!g_images[i].base) {
            g_images[i].base = base;
            int k = 0;
            for (; path[k] && k < 259; k++)
                g_images[i].path[k] = path[k];
            g_images[i].path[k] = 0;
            break;
        }
    return base;
}

/* the entry for `id` in the resource directory at `dir` (id ~0u: the first) */
static const uint8_t *res_entry(const uint8_t *root, const uint8_t *dir, uint32_t id)
{
    uint16_t named = u16(dir + 12), ids = u16(dir + 14);
    const uint8_t *e = dir + 16 + named * 8;
    for (int i = 0; i < ids; i++, e += 8)
        if (id == ~0u || u32(e) == id) {
            uint32_t off = u32(e + 4);
            return root + (off & 0x7fffffffu);
        }
    return NULL;
}

const void *plat_image_resource(const uint8_t *image, uint32_t type, uint32_t id, uint32_t *size)
{
    const uint8_t *nt = image ? nt_header(image) : NULL;
    if (!nt || !u32(DATA_DIR(nt, DIR_RESOURCE)))
        return NULL;
    const uint8_t *root = image + u32(DATA_DIR(nt, DIR_RESOURCE));
    const uint8_t *t = res_entry(root, root, type);
    const uint8_t *n = t ? res_entry(root, t, id) : NULL;
    const uint8_t *l = n ? res_entry(root, n, ~0u) : NULL;
    if (!l)
        return NULL;
    if (size)
        *size = u32(l + 4);
    return image + u32(l);
}

/* Windows-1252 for UTF-16 code units, '?' when there is none (as WideCharToMultiByte) */
static char to_1252(uint16_t c)
{
    static const uint16_t high[32] = {0x20ac, 0, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
                                      0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017d, 0,
                                      0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
                                      0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0, 0x017e, 0x0178};
    if (c < 0x80 || (c >= 0xa0 && c < 0x100))
        return (char)c;
    for (int i = 0; i < 32; i++)
        if (high[i] == c)
            return (char)(0x80 + i);
    return '?';
}

int plat_image_string(const uint8_t *image, uint32_t id, char *buf, int n)
{
    if (!buf || n <= 0)
        return 0;
    const uint8_t *p = plat_image_resource(image, 6, (id >> 4 & 0xfff) + 1, NULL);
    if (!p) {
        buf[0] = 0;
        return 0;
    }
    for (uint32_t i = 0; i < (id & 15); i++)
        p += 2 + 2 * u16(p);
    int len = u16(p), k = 0;
    for (; k < len && k < n - 1; k++)
        buf[k] = to_1252(u16(p + 2 + 2 * k));
    buf[k] = 0;
    return k;
}
