/* Raw deflate (RFC 1951) decoding */
#ifndef SETUP_INFLATE_H
#define SETUP_INFLATE_H

#include <stddef.h>
#include <stdint.h>

/* decodes in into out (at most out_cap bytes); the bytes written. *ok is 0 on bad data */
size_t inflate_raw(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_cap, int *ok);

#endif
