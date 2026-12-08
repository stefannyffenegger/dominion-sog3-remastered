/* the body of str_vprintf and str_aprintf (strfmt.c), with ARG_INT, ARG_STR, ARG_WSTR,
 * ARG_I64 and ARG_I32 reading the next argument */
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
        case T_CHAR: ch = (char)ARG_INT(); break;
        case T_WCHAR: ch = narrow((uint16_t)ARG_INT()); break;
        case T_STRING: str = ARG_STR(); break;
        case T_WSTRING: wstr = ARG_WSTR(); break;
        case T_SIGNED:
        case T_UNSIGNED:
        case T_HEX: {
            int64_t v = s.flags & F_I64 ? ARG_I64() : (int64_t)ARG_I32();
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
