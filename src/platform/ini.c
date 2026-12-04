/* The .ini files (Windows' GetPrivateProfile* and WritePrivateProfileString) as our own
 * code, on the layer's files: for the POSIX implementation, and compared with Windows'
 * under Wine by tests/platform/inicheck.c.
 *
 * Reading follows Windows' rules (as Wine has them): sections and keys are found ignoring
 * case, the first match counts; a value is the rest of its line after '=' without the blanks
 * around it, and without quotes when it is quoted ("..." or '...'); a ';' after a value is
 * part of it, and a line starting with ';' is a key like any other, only not listed; a line
 * without '=' has no value, and "[name" without its ']' is no section. A missing key gives
 * the default without its trailing blanks. A NULL section lists the sections, a NULL key the
 * section's keys (those with a value, not starting with ';'; the default, as it is, if there
 * are none): names one after another, each ending in 0, and one more 0; a list that doesn't
 * fit, even exactly, is cut, with one 0 at n - 2. A file without a folder is in the Windows
 * folder.
 *
 * Writing keeps the file as it is but for the line that changes, as Windows does (Wine
 * rewrites the whole file in its own form; inicheck compares what the files say): a key's
 * line is replaced by "key=value", a new key goes after the section's last line that is not
 * blank, a new section at the end. A NULL value deletes the key, a NULL key the whole section. */
#include "platform.h"
#include "strfmt.h"
#include <string.h> /* (memcpy, which every build has) */

#define INI_MAX (1u << 20) /* larger files are not settings */

typedef struct {
    char *text;
    uint32_t size;
} Text;

/* `file` with the Windows folder before it when it has none */
static void ini_path(const char *file, char *out, uint32_t n)
{
    int bare = 1;
    for (const char *p = file; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':')
            bare = 0;
    out[0] = 0;
    if (bare) {
        uint32_t len = plat_windows_dir(out, n);
        if (len && len + 2 < n) {
            out[len++] = '\\';
            out[len] = 0;
        } else {
            out[0] = 0;
        }
    }
    size_t at = (size_t)str_len(out), len = (size_t)str_len(file);
    if (at + len + 1 > n)
        len = n - at - 1;
    memcpy(out + at, file, len);
    out[at + len] = 0;
}

static Text ini_read(const char *file)
{
    char path[512];
    Text t = {NULL, 0};
    ini_path(file, path, sizeof path);
    PlatFile f = plat_file_open(path, PLAT_READ, PLAT_OPEN_EXISTING);
    if (!f)
        return t;
    uint32_t size = plat_file_size(f);
    if (size != 0xffffffffu && size <= INI_MAX && (t.text = plat_heap_alloc(size + 1, 0)) != NULL) {
        uint32_t done = 0;
        plat_file_read(f, t.text, size, &done);
        t.size = done;
        t.text[done] = 0;
    }
    plat_file_close(f);
    return t;
}

static int blank(char c) { return c == ' ' || c == '\t'; }

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c | 0x20 : c; }

/* the text s..e (exclusive) equals name, ignoring case */
static int same(const char *s, const char *e, const char *name)
{
    size_t n = (size_t)str_len(name);
    if ((size_t)(e - s) != n)
        return 0;
    for (size_t i = 0; i < n; i++)
        if (lower((unsigned char)s[i]) != lower((unsigned char)name[i]))
            return 0;
    return 1;
}

/* one line of the file, split up */
typedef struct {
    const char *start, *end, *next; /* the line, without and with its line break */
    int kind;                       /* 0 blank, 1 section, 2 key */
    int has_value;                  /* a key's line has '=' */
    const char *name, *name_end;    /* the section's or key's name, trimmed */
    const char *value, *value_end;  /* a key's value, trimmed (empty if there is no '=') */
} Line;

static void parse_line(const char *p, const char *limit, Line *l)
{
    l->start = p;
    while (p < limit && *p != '\n' && *p != '\r')
        p++;
    l->end = p;
    if (p < limit && *p == '\r')
        p++;
    if (p < limit && *p == '\n')
        p++;
    l->next = p;
    const char *s = l->start, *e = l->end;
    while (s < e && blank(*s))
        s++;
    while (e > s && blank(e[-1]))
        e--;
    l->kind = 0;
    l->has_value = 0;
    l->value = l->value_end = e;
    if (s == e)
        return;
    const char *close = s + 1;
    while (*s == '[' && close < e && *close != ']')
        close++;
    if (*s == '[' && close < e) { /* (without its ']' it is no section) */
        l->kind = 1;
        l->name = s + 1;
        l->name_end = close;
    } else {
        const char *eq = s;
        while (eq < e && *eq != '=')
            eq++;
        l->kind = 2;
        l->name = s;
        l->name_end = eq;
        if (eq < e) {
            l->has_value = 1;
            l->value = eq + 1;
            l->value_end = e;
        }
    }
    while (l->name < l->name_end && blank(*l->name))
        l->name++;
    while (l->name_end > l->name && blank(l->name_end[-1]))
        l->name_end--;
    while (l->value < l->value_end && blank(*l->value))
        l->value++;
}

/* copies s..e into buf (n bytes) for a list: each name ends in 0; returns 0 when it didn't
 * fit, also exactly (then the list is cut as Windows does: the name cut, one 0 at n - 2, the
 * length n - 2) */
static int list_add(char *buf, uint32_t n, uint32_t *at, const char *s, const char *e)
{
    uint32_t len = (uint32_t)(e - s);
    if (*at + len + 2 >= n) {
        if (n >= 2) {
            uint32_t room = n - 2 > *at ? n - 2 - *at : 0;
            memcpy(buf + *at, s, room);
            buf[n - 2] = 0;
            *at = n - 2;
        }
        return 0;
    }
    memcpy(buf + *at, s, len);
    *at += len;
    buf[(*at)++] = 0;
    return 1;
}

uint32_t plat_ini_string(const char *section, const char *key, const char *def, char *buf, uint32_t n,
                         const char *file)
{
    if (!buf || !n)
        return 0;
    buf[0] = 0;
    Text t = ini_read(file);
    const char *p = t.text, *limit = t.text + t.size;
    uint32_t at = 0;
    int in = 0;
    if (!section) { /* the sections' names */
        for (Line l; p && p < limit; p = l.next) {
            parse_line(p, limit, &l);
            if (l.kind == 1 && !list_add(buf, n, &at, l.name, l.name_end)) {
                plat_heap_free(t.text);
                return at;
            }
        }
        buf[at < n ? at : n - 1] = 0;
        plat_heap_free(t.text);
        return at;
    }
    for (Line l; p && p < limit; p = l.next) {
        parse_line(p, limit, &l);
        if (l.kind == 1) {
            if (in)
                break;
            in = same(l.name, l.name_end, section);
            continue;
        }
        if (!in || l.kind != 2)
            continue;
        if (!key) { /* the section's keys: those with a value, not starting with ';' */
            if (!l.has_value || *l.name == ';')
                continue;
            if (!list_add(buf, n, &at, l.name, l.name_end))
                break; /* (cut) */
            continue;
        }
        if (!l.has_value || !same(l.name, l.name_end, key))
            continue;
        const char *v = l.value, *e = l.value_end;
        if (e - v >= 2 && (*v == '"' || *v == '\'') && e[-1] == *v)
            v++, e--;
        uint32_t len = (uint32_t)(e - v);
        if (len > n - 1)
            len = n - 1;
        memcpy(buf, v, len);
        buf[len] = 0;
        plat_heap_free(t.text);
        return len;
    }
    plat_heap_free(t.text);
    if (!key && at) {
        buf[at] = 0; /* (the list's last 0; a cut list has it already) */
        return at;
    }
    /* the default: for a key without its trailing blanks; as it is for a section without keys */
    const char *d = def ? def : "";
    uint32_t len = (uint32_t)str_len(d);
    while (key && len && blank(d[len - 1]))
        len--;
    if (len > n - 1)
        len = n - 1;
    memcpy(buf, d, len);
    buf[len] = 0;
    return len;
}

/* as Windows (RtlCharToInteger with base 0): blanks, a sign, "0x" hex, "0o" octal, "0b"
 * binary or decimal, up to the first other character */
uint32_t plat_ini_int(const char *section, const char *key, int32_t def, const char *file)
{
    char buf[20];
    if (!plat_ini_string(section, key, "", buf, sizeof buf, file) || !buf[0])
        return (uint32_t)def;
    const char *p = buf;
    while (*p && (unsigned char)*p <= ' ')
        p++;
    int neg = 0;
    if (*p == '+' || *p == '-')
        neg = *p++ == '-';
    uint32_t base = 10, v = 0;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))
        base = 16, p += 2;
    else if (p[0] == '0' && (p[1] == 'o' || p[1] == 'O'))
        base = 8, p += 2;
    else if (p[0] == '0' && (p[1] == 'b' || p[1] == 'B'))
        base = 2, p += 2;
    for (;; p++) {
        uint32_t d;
        if (*p >= '0' && *p <= '9')
            d = (uint32_t)(*p - '0');
        else if (lower((unsigned char)*p) >= 'a' && lower((unsigned char)*p) <= 'f')
            d = (uint32_t)(lower((unsigned char)*p) - 'a' + 10);
        else
            break;
        if (d >= base)
            break;
        v = v * base + d;
    }
    return neg ? (uint32_t)-(int32_t)v : v;
}

/* ---- writing ---- */

typedef struct {
    char *p;
    uint32_t len, cap;
    int ok;
} Out;

static void put(Out *o, const char *s, uint32_t n)
{
    if (!o->ok || !n)
        return;
    if (o->len + n > o->cap) {
        uint32_t cap = o->cap ? o->cap * 2 : 1024;
        while (cap < o->len + n)
            cap *= 2;
        char *q = plat_heap_realloc(o->p, cap, 0);
        if (!q) {
            o->ok = 0;
            return;
        }
        o->p = q;
        o->cap = cap;
    }
    memcpy(o->p + o->len, s, n);
    o->len += n;
}

static void put_str(Out *o, const char *s) { put(o, s, (uint32_t)str_len(s)); }

static void put_key(Out *o, const char *key, const char *value)
{
    put_str(o, key);
    put_str(o, "=");
    put_str(o, value);
}

int plat_ini_write(const char *section, const char *key, const char *value, const char *file)
{
    if (!section)
        return 0; /* (on Windows only flushes its cache) */
    Text t = ini_read(file);
    const char *limit = t.text + t.size;

    /* the lines, and where the section and the key are */
    uint32_t count = 0, cap = 0;
    Line *lines = NULL;
    for (const char *p = t.text; p && p < limit;) {
        if (count == cap) {
            cap = cap ? cap * 2 : 64;
            Line *l = plat_heap_realloc(lines, cap * sizeof *l, 0);
            if (!l) {
                plat_heap_free(lines);
                plat_heap_free(t.text);
                return 0;
            }
            lines = l;
        }
        parse_line(p, limit, &lines[count]);
        p = lines[count++].next;
    }
    int32_t sec = -1, sec_end = (int32_t)count, found = -1, last = -1;
    for (uint32_t i = 0; i < count; i++) {
        if (lines[i].kind == 1) {
            if (sec >= 0) {
                sec_end = (int32_t)i;
                break;
            }
            if (same(lines[i].name, lines[i].name_end, section))
                sec = last = (int32_t)i;
        } else if (sec >= 0 && lines[i].kind == 2) {
            last = (int32_t)i;
            if (key && found < 0 && same(lines[i].name, lines[i].name_end, key))
                found = (int32_t)i;
        } else if (sec >= 0 && lines[i].kind == 0 && lines[i].end > lines[i].start) {
            const char *c = lines[i].start;
            while (c < lines[i].end && blank(*c))
                c++;
            if (c < lines[i].end) /* a comment counts as a line that is not blank */
                last = (int32_t)i;
        }
    }

    Out o = {NULL, 0, 0, 1};
    int changed = 0;
    for (uint32_t i = 0; i < count; i++) {
        const Line *l = &lines[i];
        if (!key && sec >= 0 && (int32_t)i >= sec && (int32_t)i < sec_end) {
            changed = 1; /* the section goes */
            continue;
        }
        if ((int32_t)i == found) {
            changed = 1;
            if (value) { /* the key's new line, with the old line's break */
                put_key(&o, key, value);
                put(&o, l->end, (uint32_t)(l->next - l->end));
            }
            continue;
        }
        put(&o, l->start, (uint32_t)(l->next - l->start));
        if ((int32_t)i == last && found < 0 && key && value) { /* a new key after the section's last line */
            if (l->next == l->end)
                put_str(&o, "\r\n");
            put_key(&o, key, value);
            put_str(&o, "\r\n");
            changed = 1;
        }
    }
    if (sec < 0 && key && value) { /* a new section at the end */
        if (o.len && o.p[o.len - 1] != '\n')
            put_str(&o, "\r\n");
        put_str(&o, "[");
        put_str(&o, section);
        put_str(&o, "]\r\n");
        put_key(&o, key, value);
        put_str(&o, "\r\n");
        changed = 1;
    }

    int ok = o.ok;
    if (changed && ok) {
        char path[512];
        ini_path(file, path, sizeof path);
        PlatFile f = plat_file_open(path, PLAT_WRITE, PLAT_CREATE_ALWAYS);
        uint32_t done = 0;
        ok = f && plat_file_write(f, o.p, o.len, &done) && done == o.len;
        plat_file_close(f);
    }
    plat_heap_free(o.p);
    plat_heap_free(lines);
    plat_heap_free(t.text);
    return ok;
}
