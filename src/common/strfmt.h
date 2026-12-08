/* Windows' own string helpers, as our code: wsprintfA and wvsprintfA (str_printf), lstrlenA,
 * lstrcpyA, lstrcpynA and lstrcatA (str_len and the rest), and the RECT helpers of user32
 * (rc_*). They follow Windows' rules exactly, since formats and rectangles come from the
 * original's data and the scripts too. Checked against user32 by tests/platform/strcheck.c.
 * The comparisons (lstrcmpA, lstrcmpiA) depend on the locale and are in the platform layer. */
#ifndef STRFMT_H
#define STRFMT_H

#include <stdarg.h>
#include <stdint.h>

/* wsprintfA: %[-][#][0][width][.precision][l|h|w|I|I32|I64]type with c C d i u x X p s S;
 * no floats and no '*'. At most 1024 characters with the terminating 0; the count written */
int str_printf(char *out, const char *fmt, ...);
int str_vprintf(char *out, const char *fmt, va_list ap);
#if UINTPTR_MAX > 0xffffffffu
/* the same with the arguments as 4-byte words, as a 32-bit program passes them (step 3c) */
int str_aprintf(char *out, const char *fmt, const uint32_t *args);
#endif

int str_len(const char *s);                       /* 0 for NULL */
char *str_copy(char *dst, const char *src);       /* returns dst */
char *str_copyn(char *dst, const char *src, int n); /* at most n - 1 characters and a 0 (n unsigned) */
char *str_cat(char *dst, const char *src);        /* returns dst */

/* RECT's layout: left, top, right, bottom */
typedef struct StrRect {
    int32_t left, top, right, bottom;
} StrRect;
int rc_set(void *r, int left, int top, int right, int bottom);
int rc_offset(void *r, int dx, int dy);
int rc_inflate(void *r, int dx, int dy);
int rc_empty(const void *r);
int rc_intersect(void *out, const void *a, const void *b); /* 0 and out emptied if they don't meet */
int rc_union(void *out, const void *a, const void *b);     /* empty ones left out */
int rc_contains(const void *r, int x, int y);              /* PtInRect */

#endif
