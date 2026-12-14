/* Game logic: our copies of the C library functions the original game logic used (crt.c).
 * They give the same results as the original's (Microsoft Visual C++ 5/6) library: the same
 * random numbers, the same sort order, the same x87 rounding. */
#ifndef DOMINION_ISO_CRT_H
#define DOMINION_ISO_CRT_H

#include <stddef.h>
#include <stdint.h>

/* random numbers, per thread as in the original (each thread starts with seed 1) */
void __cdecl crt_srand(uint32_t seed);
int __cdecl crt_rand(void);

/* math: results in the x87 register, computed as the original's library does */
long double __cdecl crt_sqrt(double x);
long double __cdecl crt_sin(double x);
long double __cdecl crt_cos(double x);
long double __cdecl crt_atan2(double y, double x);
long double __cdecl crt_asin(double x);
long double __cdecl crt_acos(double x);
long double __cdecl crt_hypot(double x, double y);
long double __cdecl crt_floor(double x);
long double __cdecl crt_ceil(double x);
int __cdecl crt_abs(int v);

/* strings */
char *__cdecl crt_strcpy(char *d, const char *s);
char *__cdecl crt_strcat(char *d, const char *s);
size_t __cdecl crt_strlen(const char *s);
int __cdecl crt_strcmp(const char *a, const char *b);
int __cdecl crt_strncmp(const char *a, const char *b, size_t n);
int __cdecl crt_strcmpi(const char *a, const char *b);
char *__cdecl crt_strncpy(char *d, const char *s, size_t n);
char *__cdecl crt_strchr(const char *s, int c);
char *__cdecl crt_strstr(const char *s, const char *f);
char *__cdecl crt_strpbrk(const char *s, const char *set);
char *__cdecl crt_strtok(char *s, const char *delim);
char *__cdecl crt_strrev(char *s);
char *__cdecl crt_strdup(const char *s);
int __cdecl crt_atoi(const char *s);
int __cdecl crt_isalpha(int c);
int __cdecl crt_sprintf(char *out, const char *fmt, ...);

/* sorting and searching, the original's algorithms */
void __cdecl crt_qsort(void *base, size_t num, size_t width, void *comp);
void *__cdecl crt_bsearch(const void *key, const void *base, size_t num, size_t width, void *comp);

/* files: text mode ("rt", "w+t", "a+t"); 20 slots, as the original's; closing a closed one
 * does nothing */
void *__cdecl crt_fopen(const char *name, const char *mode);
int __cdecl crt_fclose(void *f);
int __cdecl crt_feof(void *p);
char *__cdecl crt_fgets(char *buf, int n, void *f);
int __cdecl crt_fputs(const char *s, void *f);
int __cdecl crt_fseek(void *f, long off, int whence);
int __cdecl crt_access(const char *name, int mode);

/* time and threads */
int32_t __cdecl crt_time(int32_t *t);
uintptr_t __cdecl crt_beginthreadex(void *security, unsigned stack, void *start, void *arg, unsigned flags,
                                    unsigned *id);
void __cdecl crt_endthreadex(unsigned code);

#endif
