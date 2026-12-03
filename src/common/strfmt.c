/* Windows' string and rectangle helpers as our own code (strfmt.h). The formatting follows
 * user32's wvsprintfA as Wine has it, which is what the game has run on. */
#include <stddef.h>
#include "strfmt.h"

#define F_LEFT 1
#define F_HASH 2
#define F_ZERO 4
#define F_LONG 8
#define F_SHORT 0x10
#define F_UPPER 0x20
#define F_WIDE 0x40
#define F_I64 0x100

enum { T_CHAR, T_WCHAR, T_STRING, T_WSTRING, T_SIGNED, T_UNSIGNED, T_HEX, T_UNKNOWN };

typedef struct {
    unsigned flags, width, precision;
    int type;
} Spec;

static const char *parse(const char *p, Spec *s)
{
    s->flags = s->width = s->precision = 0;
    if (*p == '-')
        s->flags |= F_LEFT, p++;
    if (*p == '#')
        s->flags |= F_HASH, p++;
    if (*p == '0')
        s->flags |= F_ZERO, p++;
    while (*p >= '0' && *p <= '9')
        s->width = s->width * 10 + (unsigned)(*p++ - '0');
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9')
            s->precision = s->precision * 10 + (unsigned)(*p++ - '0');
    }
    if (*p == 'l')
        s->flags |= F_LONG, p++;
    else if (*p == 'h')
        s->flags |= F_SHORT, p++;
    else if (*p == 'w')
        s->flags |= F_WIDE, p++;
    else if (*p == 'I') {
        if (p[1] == '6' && p[2] == '4')
            s->flags |= F_I64, p += 3;
        else if (p[1] == '3' && p[2] == '2')
            p += 3;
        else
            p++; /* pointer-sized: 32 bits here */
    }
    switch (*p) {
    case 'c': s->type = s->flags & F_LONG ? T_WCHAR : T_CHAR; break;
    case 'C': s->type = s->flags & F_SHORT ? T_CHAR : T_WCHAR; break;
    case 'd':
    case 'i': s->type = T_SIGNED; break;
    case 's': s->type = s->flags & (F_LONG | F_WIDE) ? T_WSTRING : T_STRING; break;
    case 'S': s->type = s->flags & (F_SHORT | F_WIDE) ? T_STRING : T_WSTRING; break;
    case 'u': s->type = T_UNSIGNED; break;
    case 'p':
        s->width = 8;
        s->flags |= F_ZERO;
        /* fall through */
    case 'X':
        s->flags |= F_UPPER;
        /* fall through */
    case 'x': s->type = T_HEX; break;
    default: /* printed as an ordinary character */
        s->type = T_UNKNOWN;
        p--;
        break;
    }
    return p + 1;
}

/* a wide character as Windows-1252 would get it; only ASCII is expected */
static char narrow(uint16_t c) { return c < 0x100 ? (char)c : '?'; }

int str_vprintf(char *out, const char *fmt, va_list ap)
{
    char *p = out, number[24];
    unsigned maxlen = 1024;
    while (*fmt && maxlen > 1) {
        if (*fmt != '%' || fmt[1] == '%') {
            fmt += *fmt == '%';
            *p++ = *fmt++;
            maxlen--;
            continue;
        }
        Spec s;
        fmt = parse(fmt + 1, &s);
        const char *str = NULL;
        const uint16_t *wstr = NULL;
        char ch = 0;
        uint64_t num = 0;
        int neg = 0;
        switch (s.type) {
        case T_CHAR: ch = (char)va_arg(ap, int); break;
        case T_WCHAR: ch = narrow((uint16_t)va_arg(ap, int)); break;
        case T_STRING: str = va_arg(ap, const char *); break;
        case T_WSTRING: wstr = va_arg(ap, const uint16_t *); break;
        case T_SIGNED:
        case T_UNSIGNED:
        case T_HEX: {
            int64_t v = s.flags & F_I64 ? va_arg(ap, int64_t) : (int64_t)va_arg(ap, int32_t);
            if (s.type == T_SIGNED && v < 0)
                neg = 1, num = (uint64_t)-v;
            else
                num = s.flags & F_I64 ? (uint64_t)v : (uint32_t)v;
            break;
        }
        default: break;
        }

        /* the length and the precision, as WPRINTF_GetLen */
        unsigned room = maxlen - 1, len = 0;
        if (s.flags & F_LEFT)
            s.flags &= ~F_ZERO;
        if (s.width > room)
            s.width = room;
        switch (s.type) {
        case T_CHAR:
        case T_WCHAR: len = s.precision = 1; break;
        case T_STRING:
            if (!str)
                str = "(null)";
            for (len = 0; !s.precision || len < s.precision; len++)
                if (!str[len])
                    break;
            if (len > room)
                len = room;
            s.precision = len;
            break;
        case T_WSTRING: {
            static const uint16_t null_w[] = {'(', 'n', 'u', 'l', 'l', ')', 0};
            if (!wstr)
                wstr = null_w;
            for (len = 0; !s.precision || len < s.precision; len++)
                if (!wstr[len])
                    break;
            if (len > room)
                len = room;
            s.precision = len;
            break;
        }
        case T_SIGNED:
        case T_UNSIGNED:
        case T_HEX: {
            const char *digits = s.flags & F_UPPER ? "0123456789ABCDEF" : "0123456789abcdef";
            unsigned base = s.type == T_HEX ? 16 : 10;
            char tmp[24], *t = tmp, *d = number;
            if (neg)
                *d++ = '-';
            do {
                *t++ = digits[num % base];
                num /= base;
            } while (num);
            while (t > tmp)
                *d++ = *--t;
            len = (unsigned)(d - number);
            if (len > room)
                len = room;
            if (s.precision < len)
                s.precision = len;
            if (s.precision > room)
                s.precision = room;
            if ((s.flags & F_ZERO) && s.width > s.precision)
                s.precision = s.width;
            if (s.type == T_HEX && (s.flags & F_HASH))
                len += 2;
            break;
        }
        default: len = 0; break;
        }

        if (!(s.flags & F_LEFT))
            for (unsigned i = s.precision; i < s.width; i++, maxlen--)
                *p++ = ' ';
        if (s.type == T_UNKNOWN) /* (after the padding, as in user32) */
            continue;
        switch (s.type) {
        case T_CHAR:
        case T_WCHAR: *p++ = ch; break;
        case T_STRING:
            for (unsigned i = 0; i < len; i++)
                *p++ = str[i];
            break;
        case T_WSTRING:
            for (unsigned i = 0; i < len; i++)
                *p++ = narrow(wstr[i]);
            break;
        case T_HEX:
            if ((s.flags & F_HASH) && maxlen > 3) {
                *p++ = '0';
                *p++ = s.flags & F_UPPER ? 'X' : 'x';
                maxlen -= 2;
                len -= 2;
            }
            /* fall through */
        default: {
            unsigned sign = 0;
            if (number[0] == '-')
                *p++ = '-', sign = 1;
            for (unsigned i = len; i < s.precision; i++, maxlen--)
                *p++ = '0';
            for (unsigned i = sign; i < len; i++)
                *p++ = number[i];
            break;
        }
        }
        if (s.flags & F_LEFT)
            for (unsigned i = s.precision; i < s.width; i++, maxlen--)
                *p++ = ' ';
        maxlen -= len;
    }
    *p = 0;
    return maxlen > 1 ? (int)(p - out) : 1024; /* cut at the limit: 1024, as user32 */
}

int str_printf(char *out, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = str_vprintf(out, fmt, ap);
    va_end(ap);
    return n;
}

int str_len(const char *s)
{
    int n = 0;
    if (s)
        while (s[n])
            n++;
    return n;
}

char *str_copy(char *dst, const char *src)
{
    char *d = dst;
    while ((*d++ = *src++) != 0)
        ;
    return dst;
}

char *str_copyn(char *dst, const char *src, int n)
{
    char *d = dst;
    unsigned count = (unsigned)n; /* unsigned, as user32: a negative n copies it all */
    while (count > 1 && *src)
        count--, *d++ = *src++;
    if (count)
        *d = 0;
    return dst;
}

char *str_cat(char *dst, const char *src)
{
    str_copy(dst + str_len(dst), src);
    return dst;
}

/* ---- rectangles ---- */

#define RC(p) ((StrRect *)(p))
#define CRC(p) ((const StrRect *)(p))

int rc_set(void *r, int left, int top, int right, int bottom)
{
    if (!r)
        return 0;
    RC(r)->left = left, RC(r)->top = top, RC(r)->right = right, RC(r)->bottom = bottom;
    return 1;
}

int rc_offset(void *r, int dx, int dy)
{
    if (!r)
        return 0;
    RC(r)->left += dx, RC(r)->right += dx, RC(r)->top += dy, RC(r)->bottom += dy;
    return 1;
}

int rc_inflate(void *r, int dx, int dy)
{
    if (!r)
        return 0;
    RC(r)->left -= dx, RC(r)->top -= dy, RC(r)->right += dx, RC(r)->bottom += dy;
    return 1;
}

int rc_empty(const void *r) { return !r || CRC(r)->right <= CRC(r)->left || CRC(r)->bottom <= CRC(r)->top; }

int rc_intersect(void *out, const void *a, const void *b)
{
    if (!out || !a || !b)
        return 0;
    const StrRect *x = a, *y = b;
    if (rc_empty(x) || rc_empty(y) || x->left >= y->right || y->left >= x->right || x->top >= y->bottom ||
        y->top >= x->bottom) {
        rc_set(out, 0, 0, 0, 0);
        return 0;
    }
    StrRect r = {x->left > y->left ? x->left : y->left, x->top > y->top ? x->top : y->top,
                 x->right < y->right ? x->right : y->right, x->bottom < y->bottom ? x->bottom : y->bottom};
    *RC(out) = r;
    return 1;
}

int rc_union(void *out, const void *a, const void *b)
{
    if (!out || !a || !b)
        return 0;
    const StrRect *x = a, *y = b;
    if (rc_empty(x)) {
        if (rc_empty(y)) {
            rc_set(out, 0, 0, 0, 0);
            return 0;
        }
        *RC(out) = *y;
    } else if (rc_empty(y)) {
        *RC(out) = *x;
    } else {
        StrRect r = {x->left < y->left ? x->left : y->left, x->top < y->top ? x->top : y->top,
                     x->right > y->right ? x->right : y->right, x->bottom > y->bottom ? x->bottom : y->bottom};
        *RC(out) = r;
    }
    return 1;
}

int rc_contains(const void *r, int x, int y)
{
    return r && x >= CRC(r)->left && x < CRC(r)->right && y >= CRC(r)->top && y < CRC(r)->bottom;
}
