/* Raw deflate (RFC 1951) decoding, for the InstallShield cabinet's compressed files. */
#include "inflate.h"
#include <string.h>

typedef struct {
    const uint8_t *in;
    size_t in_len, pos;
    uint32_t bits;
    int nbits;
    uint8_t *out;
    size_t out_len, out_cap;
    int error;
} State;

typedef struct {
    uint16_t count[16];  /* codes of each length */
    uint16_t symbol[320]; /* symbols by code */
} Huffman;

static int bits(State *s, int n)
{
    while (s->nbits < n) {
        if (s->pos >= s->in_len) {
            s->error = 1;
            return 0;
        }
        s->bits |= (uint32_t)s->in[s->pos++] << s->nbits;
        s->nbits += 8;
    }
    int v = (int)(s->bits & ((1u << n) - 1));
    s->bits >>= n;
    s->nbits -= n;
    return v;
}

static void put(State *s, uint8_t c)
{
    if (s->out_len < s->out_cap)
        s->out[s->out_len++] = c;
    else
        s->error = 1;
}

static void build(Huffman *h, const uint8_t *lengths, int n)
{
    uint16_t offs[16];
    memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++)
        h->count[lengths[i]]++;
    h->count[0] = 0;
    offs[1] = 0;
    for (int i = 1; i < 15; i++)
        offs[i + 1] = (uint16_t)(offs[i] + h->count[i]);
    for (int i = 0; i < n; i++)
        if (lengths[i])
            h->symbol[offs[lengths[i]]++] = (uint16_t)i;
}

static int decode(State *s, const Huffman *h)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; len++) {
        code |= bits(s, 1);
        int count = h->count[len];
        if (code - count < first)
            return h->symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
        if (s->error)
            return -1;
    }
    s->error = 1;
    return -1;
}

static const uint16_t len_base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                      35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t len_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t dist_base[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                                       257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t dist_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

static void codes(State *s, const Huffman *lit, const Huffman *dist)
{
    for (;;) {
        int sym = decode(s, lit);
        if (s->error)
            return;
        if (sym < 256) {
            put(s, (uint8_t)sym);
        } else if (sym == 256) {
            return;
        } else {
            sym -= 257;
            if (sym >= 29) {
                s->error = 1;
                return;
            }
            int len = len_base[sym] + bits(s, len_extra[sym]);
            int d = decode(s, dist);
            if (d < 0 || d >= 30) {
                s->error = 1;
                return;
            }
            size_t back = (size_t)dist_base[d] + (size_t)bits(s, dist_extra[d]);
            if (back > s->out_len) {
                s->error = 1;
                return;
            }
            while (len-- && !s->error)
                put(s, s->out[s->out_len - back]);
        }
        if (s->error)
            return;
    }
}

static void fixed(State *s)
{
    uint8_t l[320];
    Huffman lit, dist;
    int i = 0;
    for (; i < 144; i++) l[i] = 8;
    for (; i < 256; i++) l[i] = 9;
    for (; i < 280; i++) l[i] = 7;
    for (; i < 288; i++) l[i] = 8;
    build(&lit, l, 288);
    for (i = 0; i < 30; i++) l[i] = 5;
    build(&dist, l, 30);
    codes(s, &lit, &dist);
}

static void dynamic(State *s)
{
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    uint8_t l[320];
    Huffman lit, dist;
    int nlen = bits(s, 5) + 257, ndist = bits(s, 5) + 1, ncode = bits(s, 4) + 4;
    if (nlen > 286 || ndist > 30) {
        s->error = 1;
        return;
    }
    memset(l, 0, 19);
    for (int i = 0; i < ncode; i++)
        l[order[i]] = (uint8_t)bits(s, 3);
    build(&lit, l, 19);
    int i = 0;
    while (i < nlen + ndist && !s->error) {
        int sym = decode(s, &lit), rep = 0;
        uint8_t v = 0;
        if (sym < 0)
            return;
        if (sym < 16) {
            l[i++] = (uint8_t)sym;
            continue;
        }
        if (sym == 16) {
            if (!i) {
                s->error = 1;
                return;
            }
            v = l[i - 1];
            rep = 3 + bits(s, 2);
        } else if (sym == 17) {
            rep = 3 + bits(s, 3);
        } else {
            rep = 11 + bits(s, 7);
        }
        if (i + rep > nlen + ndist) {
            s->error = 1;
            return;
        }
        while (rep--)
            l[i++] = v;
    }
    build(&lit, l, nlen);
    build(&dist, l + nlen, ndist);
    codes(s, &lit, &dist);
}

size_t inflate_raw(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_cap, int *ok)
{
    State s = {in, in_len, 0, 0, 0, out, 0, out_cap, 0};
    int last;
    do {
        if (s.pos >= s.in_len && s.nbits < 8) /* (a chunk may end without a last block: done) */
            break;
        last = bits(&s, 1);
        int type = bits(&s, 2);
        if (s.error)
            break;
        if (type == 0) { /* stored */
            s.bits = 0, s.nbits = 0;
            if (s.pos + 4 > s.in_len) {
                s.error = 1;
                break;
            }
            unsigned len = s.in[s.pos] | s.in[s.pos + 1] << 8;
            s.pos += 4;
            if (s.pos + len > s.in_len) {
                s.error = 1;
                break;
            }
            for (unsigned i = 0; i < len; i++)
                put(&s, s.in[s.pos + i]);
            s.pos += len;
        } else if (type == 1) {
            fixed(&s);
        } else if (type == 2) {
            dynamic(&s);
        } else {
            s.error = 1;
        }
    } while (!last && !s.error);
    if (ok)
        *ok = !s.error;
    return s.out_len;
}
