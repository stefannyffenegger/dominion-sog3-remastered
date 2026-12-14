/* Our copies of the C library functions the original game logic used (its own copy of
 * Microsoft Visual C++ 5/6's library, 0x100f46f4 on). Where the game's outcome depends on
 * them they follow that library exactly:
 *   rand/srand: the same formula, a state per thread starting at 1;
 *   qsort: the same algorithm (not a stable sort: equal elements end up as in the original);
 *   the math functions: the same x87 instructions under the same control word (most run at
 *     64-bit precision with round-to-nearest, sqrt at 53-bit with the caller's rounding);
 *   files: text mode (CR LF read as LF, Ctrl-Z ends a file, LF written as CR LF), 20 slots,
 *     closing a closed one does nothing (sdl.c closes the AI file again on every line).
 * The rest only needs the C standard's results. */
#include "wintypes.h"
#include <stdarg.h>
#include "crt.h"
#include "platform.h"

/* ---- random numbers ---- */

static uint32_t g_rand_slot = PLAT_TLS_NONE;

/* the thread slot for the state, made on first use; the state is kept XOR 1, so a thread's
 * empty slot (0) means seed 1, as in the original */
static void rand_slot(void)
{
    if (g_rand_slot == PLAT_TLS_NONE) {
        uint32_t s = plat_tls_alloc();
        if (plat_atomic_cas((volatile int32_t *)&g_rand_slot, (int32_t)s, (int32_t)PLAT_TLS_NONE) != (int32_t)PLAT_TLS_NONE)
            plat_tls_free(s);
    }
}

void __cdecl crt_srand(uint32_t seed)
{
    rand_slot();
    plat_tls_set(g_rand_slot, (void *)(uintptr_t)(seed ^ 1));
}

int __cdecl crt_rand(void)
{
    rand_slot();
    uint32_t s = (uint32_t)(uintptr_t)plat_tls_get(g_rand_slot) ^ 1;
    s = s * 214013u + 2531011u;
    plat_tls_set(g_rand_slot, (void *)(uintptr_t)(s ^ 1));
    return (int)(s >> 16 & 0x7fff);
}

/* ---- math, in x87 code as the original's library computes it ----
 * The control word for the computation: 0x133f (64-bit precision, round to nearest, all
 * exceptions masked) for sin, cos, asin, acos, atan2 and hypot; for sqrt the caller's
 * rounding at 53-bit precision; floor and ceil round down or up. The caller's control
 * word is restored before returning; the result stays in the x87 register. */
#if UINTPTR_MAX == 0xffffffffu
__asm__(".intel_syntax noprefix\n"
        ".text\n"
        ".globl " ASM_SYM("crt_sqrt") "\n"
        ASM_SYM("crt_sqrt") ":\n"
        "    sub esp, 4\n"
        "    fnstcw [esp]\n"
        "    mov ax, [esp]\n"
        "    and ax, 0xfc00\n"
        "    or ax, 0x023f\n"
        "    mov [esp+2], ax\n"
        "    fldcw [esp+2]\n"
        "    fld qword ptr [esp+8]\n"
        "    fsqrt\n"
        "    fldcw [esp]\n"
        "    add esp, 4\n"
        "    ret\n"

        ".globl " ASM_SYM("crt_sin") "\n"
        ASM_SYM("crt_sin") ":\n"
        "    sub esp, 4\n"
        "    fnstcw [esp]\n"
        "    mov word ptr [esp+2], 0x133f\n"
        "    fldcw [esp+2]\n"
        "    fld qword ptr [esp+8]\n"
        "    fsin\n"
        "    fldcw [esp]\n"
        "    add esp, 4\n"
        "    ret\n"

        ".globl " ASM_SYM("crt_cos") "\n"
        ASM_SYM("crt_cos") ":\n"
        "    sub esp, 4\n"
        "    fnstcw [esp]\n"
        "    mov word ptr [esp+2], 0x133f\n"
        "    fldcw [esp+2]\n"
        "    fld qword ptr [esp+8]\n"
        "    fcos\n"
        "    fldcw [esp]\n"
        "    add esp, 4\n"
        "    ret\n"

        /* asin: a = |x|, s = sqrt((1 - a) * (1 + a)), atan(a / s), negated for a negative x (but not
         * the NaN of an x outside -1..1) */
        ".globl " ASM_SYM("crt_asin") "\n"
        ASM_SYM("crt_asin") ":\n"
        "    sub esp, 4\n"
        "    fnstcw [esp]\n"
        "    mov word ptr [esp+2], 0x133f\n"
        "    fldcw [esp+2]\n"
        "    fld qword ptr [esp+8]\n"
        "    call iso_asin_root\n"
        "    fpatan\n"
        "    test byte ptr [esp+15], 0x80\n"
        "    jz 1f\n"
        "    fxam\n" /* outside -1..1 the original returns its error NaN as it is */
        "    fnstsw ax\n"
        "    and ah, 0x45\n"
        "    cmp ah, 0x01\n"
        "    je 1f\n"
        "    fchs\n"
        "1:  fldcw [esp]\n"
        "    add esp, 4\n"
        "    ret\n"

        /* acos: atan(s / a), pi minus that for a negative x */
        ".globl " ASM_SYM("crt_acos") "\n"
        ASM_SYM("crt_acos") ":\n"
        "    sub esp, 4\n"
        "    fnstcw [esp]\n"
        "    mov word ptr [esp+2], 0x133f\n"
        "    fldcw [esp+2]\n"
        "    fld qword ptr [esp+8]\n"
        "    call iso_asin_root\n"
        "    fxch st(1)\n"
        "    fpatan\n"
        "    test byte ptr [esp+15], 0x80\n"
        "    jz 1f\n"
        "    fldpi\n"
        "    fsubrp st(1), st\n"
        "1:  fldcw [esp]\n"
        "    add esp, 4\n"
        "    ret\n"

        /* x in st(0) -> st(0) = sqrt((1 - |x|) * (1 + |x|)), st(1) = |x| */
        "iso_asin_root:\n"
        "    fabs\n"
        "    fld st(0)\n"
        "    fld st(0)\n"
        "    fld1\n"
        "    fsubrp st(1), st\n"
        "    fxch st(1)\n"
        "    fld1\n"
        "    faddp st(1), st\n"
        "    fmulp st(1), st\n"
        "    fsqrt\n"
        "    ret\n"

        /* atan2(y, x): atan(|y| / |x|); pi minus that for a negative x; negated for a negative y */
        ".globl " ASM_SYM("crt_atan2") "\n"
        ASM_SYM("crt_atan2") ":\n"
        "    sub esp, 4\n"
        "    fnstcw [esp]\n"
        "    mov word ptr [esp+2], 0x133f\n"
        "    fldcw [esp+2]\n"
        "    fld qword ptr [esp+8]\n"
        "    fabs\n"
        "    fld qword ptr [esp+16]\n"
        "    fabs\n"
        "    fpatan\n"
        "    test byte ptr [esp+23], 0x80\n"
        "    jz 1f\n"
        "    fldpi\n"
        "    fsubrp st(1), st\n"
        "1:  test byte ptr [esp+15], 0x80\n"
        "    jz 2f\n"
        "    fchs\n"
        "2:  fldcw [esp]\n"
        "    add esp, 4\n"
        "    ret\n"

        /* hypot(x, y): m = max(|x|, |y|) (0 gives 0); x / m and y / m as doubles; the sum of
         * their squares as a double; its square root (53-bit); times m, as a double */
        ".globl " ASM_SYM("crt_hypot") "\n"
        ASM_SYM("crt_hypot") ":\n"
        "    push ebp\n"
        "    mov ebp, esp\n"
        "    sub esp, 24\n"
        "    fnstcw [ebp-2]\n"
        "    mov word ptr [ebp-4], 0x133f\n"
        "    fldcw [ebp-4]\n"
        "    fld qword ptr [ebp+8]\n"
        "    fabs\n"
        "    fstp qword ptr [ebp+8]\n"
        "    fld qword ptr [ebp+16]\n"
        "    fabs\n"
        "    fstp qword ptr [ebp+16]\n"
        "    fld qword ptr [ebp+16]\n"
        "    fld qword ptr [ebp+8]\n"
        "    fcom st(1)\n"
        "    fnstsw ax\n"
        "    test ah, 1\n"
        "    jnz 1f\n"
        "    fxch st(1)\n"
        "1:  fstp st(0)\n"
        "    fldz\n"
        "    fcomp st(1)\n"
        "    fnstsw ax\n"
        "    fstp qword ptr [ebp-12]\n"
        "    test ah, 0x40\n"
        "    jz 2f\n"
        "    fldcw [ebp-2]\n"
        "    fldz\n"
        "    leave\n"
        "    ret\n"
        "2:  fld qword ptr [ebp+8]\n"
        "    fdiv qword ptr [ebp-12]\n"
        "    fstp qword ptr [ebp+8]\n"
        "    fld qword ptr [ebp+16]\n"
        "    fdiv qword ptr [ebp-12]\n"
        "    fst qword ptr [ebp+16]\n"
        "    fmul qword ptr [ebp+16]\n"
        "    fld qword ptr [ebp+8]\n"
        "    fmul qword ptr [ebp+8]\n"
        "    faddp st(1), st\n"
        "    fstp qword ptr [ebp-20]\n"
        "    mov word ptr [ebp-4], 0x123f\n"
        "    fldcw [ebp-4]\n"
        "    fld qword ptr [ebp-20]\n"
        "    fsqrt\n"
        "    mov word ptr [ebp-4], 0x133f\n"
        "    fldcw [ebp-4]\n"
        "    fstp qword ptr [ebp-20]\n"
        "    fld qword ptr [ebp-20]\n"
        "    fmul qword ptr [ebp-12]\n"
        "    fstp qword ptr [ebp-20]\n"
        "    fldcw [ebp-2]\n"
        "    fld qword ptr [ebp-20]\n"
        "    leave\n"
        "    ret\n"

        ".globl " ASM_SYM("crt_floor") "\n"
        ASM_SYM("crt_floor") ":\n"
        "    sub esp, 4\n"
        "    fnstcw [esp]\n"
        "    mov word ptr [esp+2], 0x173f\n"
        "    fldcw [esp+2]\n"
        "    fld qword ptr [esp+8]\n"
        "    frndint\n"
        "    fldcw [esp]\n"
        "    add esp, 4\n"
        "    ret\n"

        ".globl " ASM_SYM("crt_ceil") "\n"
        ASM_SYM("crt_ceil") ":\n"
        "    sub esp, 4\n"
        "    fnstcw [esp]\n"
        "    mov word ptr [esp+2], 0x1b3f\n"
        "    fldcw [esp+2]\n"
        "    fld qword ptr [esp+8]\n"
        "    frndint\n"
        "    fldcw [esp]\n"
        "    add esp, 4\n"
        "    ret\n"
        ".att_syntax prefix\n");
#else
/* The same on 64-bit: the double arguments come in xmm0 and xmm1 and are put where the
 * 32-bit code finds them ([rsp+8], [rsp+16]); the result stays in the x87 register, as
 * the 64-bit ABI returns a long double. */
__asm__(".intel_syntax noprefix\n"
        ".text\n"
        ".globl " ASM_SYM("crt_sqrt") "\n"
        ASM_SYM("crt_sqrt") ":\n"
        "    sub rsp, 24\n"
        "    movsd qword ptr [rsp+8], xmm0\n"
        "    movsd qword ptr [rsp+16], xmm1\n"
        "    fnstcw [rsp]\n"
        "    mov ax, [rsp]\n"
        "    and ax, 0xfc00\n"
        "    or ax, 0x023f\n"
        "    mov [rsp+2], ax\n"
        "    fldcw [rsp+2]\n"
        "    fld qword ptr [rsp+8]\n"
        "    fsqrt\n"
        "    fldcw [rsp]\n"
        "    add rsp, 24\n"
        "    ret\n"

        ".globl " ASM_SYM("crt_sin") "\n"
        ASM_SYM("crt_sin") ":\n"
        "    sub rsp, 24\n"
        "    movsd qword ptr [rsp+8], xmm0\n"
        "    movsd qword ptr [rsp+16], xmm1\n"
        "    fnstcw [rsp]\n"
        "    mov word ptr [rsp+2], 0x133f\n"
        "    fldcw [rsp+2]\n"
        "    fld qword ptr [rsp+8]\n"
        "    fsin\n"
        "    fldcw [rsp]\n"
        "    add rsp, 24\n"
        "    ret\n"

        ".globl " ASM_SYM("crt_cos") "\n"
        ASM_SYM("crt_cos") ":\n"
        "    sub rsp, 24\n"
        "    movsd qword ptr [rsp+8], xmm0\n"
        "    movsd qword ptr [rsp+16], xmm1\n"
        "    fnstcw [rsp]\n"
        "    mov word ptr [rsp+2], 0x133f\n"
        "    fldcw [rsp+2]\n"
        "    fld qword ptr [rsp+8]\n"
        "    fcos\n"
        "    fldcw [rsp]\n"
        "    add rsp, 24\n"
        "    ret\n"

        /* asin: a = |x|, s = sqrt((1 - a) * (1 + a)), atan(a / s), negated for a negative x (but not
         * the NaN of an x outside -1..1) */
        ".globl " ASM_SYM("crt_asin") "\n"
        ASM_SYM("crt_asin") ":\n"
        "    sub rsp, 24\n"
        "    movsd qword ptr [rsp+8], xmm0\n"
        "    movsd qword ptr [rsp+16], xmm1\n"
        "    fnstcw [rsp]\n"
        "    mov word ptr [rsp+2], 0x133f\n"
        "    fldcw [rsp+2]\n"
        "    fld qword ptr [rsp+8]\n"
        "    call iso_asin_root\n"
        "    fpatan\n"
        "    test byte ptr [rsp+15], 0x80\n"
        "    jz 1f\n"
        "    fxam\n" /* outside -1..1 the original returns its error NaN as it is */
        "    fnstsw ax\n"
        "    and ah, 0x45\n"
        "    cmp ah, 0x01\n"
        "    je 1f\n"
        "    fchs\n"
        "1:  fldcw [rsp]\n"
        "    add rsp, 24\n"
        "    ret\n"

        /* acos: atan(s / a), pi minus that for a negative x */
        ".globl " ASM_SYM("crt_acos") "\n"
        ASM_SYM("crt_acos") ":\n"
        "    sub rsp, 24\n"
        "    movsd qword ptr [rsp+8], xmm0\n"
        "    movsd qword ptr [rsp+16], xmm1\n"
        "    fnstcw [rsp]\n"
        "    mov word ptr [rsp+2], 0x133f\n"
        "    fldcw [rsp+2]\n"
        "    fld qword ptr [rsp+8]\n"
        "    call iso_asin_root\n"
        "    fxch st(1)\n"
        "    fpatan\n"
        "    test byte ptr [rsp+15], 0x80\n"
        "    jz 1f\n"
        "    fldpi\n"
        "    fsubrp st(1), st\n"
        "1:  fldcw [rsp]\n"
        "    add rsp, 24\n"
        "    ret\n"

        /* x in st(0) -> st(0) = sqrt((1 - |x|) * (1 + |x|)), st(1) = |x| */
        "iso_asin_root:\n"
        "    fabs\n"
        "    fld st(0)\n"
        "    fld st(0)\n"
        "    fld1\n"
        "    fsubrp st(1), st\n"
        "    fxch st(1)\n"
        "    fld1\n"
        "    faddp st(1), st\n"
        "    fmulp st(1), st\n"
        "    fsqrt\n"
        "    ret\n"

        /* atan2(y, x): atan(|y| / |x|); pi minus that for a negative x; negated for a negative y */
        ".globl " ASM_SYM("crt_atan2") "\n"
        ASM_SYM("crt_atan2") ":\n"
        "    sub rsp, 24\n"
        "    movsd qword ptr [rsp+8], xmm0\n"
        "    movsd qword ptr [rsp+16], xmm1\n"
        "    fnstcw [rsp]\n"
        "    mov word ptr [rsp+2], 0x133f\n"
        "    fldcw [rsp+2]\n"
        "    fld qword ptr [rsp+8]\n"
        "    fabs\n"
        "    fld qword ptr [rsp+16]\n"
        "    fabs\n"
        "    fpatan\n"
        "    test byte ptr [rsp+23], 0x80\n"
        "    jz 1f\n"
        "    fldpi\n"
        "    fsubrp st(1), st\n"
        "1:  test byte ptr [rsp+15], 0x80\n"
        "    jz 2f\n"
        "    fchs\n"
        "2:  fldcw [rsp]\n"
        "    add rsp, 24\n"
        "    ret\n"

        /* hypot(x, y): m = max(|x|, |y|) (0 gives 0); x / m and y / m as doubles; the sum of
         * their squares as a double; its square root (53-bit); times m, as a double */
        ".globl " ASM_SYM("crt_hypot") "\n"
        ASM_SYM("crt_hypot") ":\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 48\n"
        "    movsd qword ptr [rbp-32], xmm0\n"
        "    movsd qword ptr [rbp-40], xmm1\n"
        "    fnstcw [rbp-2]\n"
        "    mov word ptr [rbp-4], 0x133f\n"
        "    fldcw [rbp-4]\n"
        "    fld qword ptr [rbp-32]\n"
        "    fabs\n"
        "    fstp qword ptr [rbp-32]\n"
        "    fld qword ptr [rbp-40]\n"
        "    fabs\n"
        "    fstp qword ptr [rbp-40]\n"
        "    fld qword ptr [rbp-40]\n"
        "    fld qword ptr [rbp-32]\n"
        "    fcom st(1)\n"
        "    fnstsw ax\n"
        "    test ah, 1\n"
        "    jnz 1f\n"
        "    fxch st(1)\n"
        "1:  fstp st(0)\n"
        "    fldz\n"
        "    fcomp st(1)\n"
        "    fnstsw ax\n"
        "    fstp qword ptr [rbp-12]\n"
        "    test ah, 0x40\n"
        "    jz 2f\n"
        "    fldcw [rbp-2]\n"
        "    fldz\n"
        "    leave\n"
        "    ret\n"
        "2:  fld qword ptr [rbp-32]\n"
        "    fdiv qword ptr [rbp-12]\n"
        "    fstp qword ptr [rbp-32]\n"
        "    fld qword ptr [rbp-40]\n"
        "    fdiv qword ptr [rbp-12]\n"
        "    fst qword ptr [rbp-40]\n"
        "    fmul qword ptr [rbp-40]\n"
        "    fld qword ptr [rbp-32]\n"
        "    fmul qword ptr [rbp-32]\n"
        "    faddp st(1), st\n"
        "    fstp qword ptr [rbp-20]\n"
        "    mov word ptr [rbp-4], 0x123f\n"
        "    fldcw [rbp-4]\n"
        "    fld qword ptr [rbp-20]\n"
        "    fsqrt\n"
        "    mov word ptr [rbp-4], 0x133f\n"
        "    fldcw [rbp-4]\n"
        "    fstp qword ptr [rbp-20]\n"
        "    fld qword ptr [rbp-20]\n"
        "    fmul qword ptr [rbp-12]\n"
        "    fstp qword ptr [rbp-20]\n"
        "    fldcw [rbp-2]\n"
        "    fld qword ptr [rbp-20]\n"
        "    leave\n"
        "    ret\n"

        ".globl " ASM_SYM("crt_floor") "\n"
        ASM_SYM("crt_floor") ":\n"
        "    sub rsp, 24\n"
        "    movsd qword ptr [rsp+8], xmm0\n"
        "    movsd qword ptr [rsp+16], xmm1\n"
        "    fnstcw [rsp]\n"
        "    mov word ptr [rsp+2], 0x173f\n"
        "    fldcw [rsp+2]\n"
        "    fld qword ptr [rsp+8]\n"
        "    frndint\n"
        "    fldcw [rsp]\n"
        "    add rsp, 24\n"
        "    ret\n"

        ".globl " ASM_SYM("crt_ceil") "\n"
        ASM_SYM("crt_ceil") ":\n"
        "    sub rsp, 24\n"
        "    movsd qword ptr [rsp+8], xmm0\n"
        "    movsd qword ptr [rsp+16], xmm1\n"
        "    fnstcw [rsp]\n"
        "    mov word ptr [rsp+2], 0x1b3f\n"
        "    fldcw [rsp+2]\n"
        "    fld qword ptr [rsp+8]\n"
        "    frndint\n"
        "    fldcw [rsp]\n"
        "    add rsp, 24\n"
        "    ret\n"
        ".att_syntax prefix\n");
#endif

int __cdecl crt_abs(int v) { return v < 0 ? -v : v; }

/* ---- strings ---- */

char *__cdecl crt_strcpy(char *d, const char *s)
{
    char *r = d;
    while ((*d++ = *s++))
        ;
    return r;
}

char *__cdecl crt_strcat(char *d, const char *s)
{
    crt_strcpy(d + crt_strlen(d), s);
    return d;
}

size_t __cdecl crt_strlen(const char *s)
{
    const char *p = s;
    while (*p)
        p++;
    return (size_t)(p - s);
}

int __cdecl crt_strcmp(const char *a, const char *b)
{
    const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
    while (*x && *x == *y)
        x++, y++;
    return *x < *y ? -1 : *x > *y;
}

int __cdecl crt_strncmp(const char *a, const char *b, size_t n)
{
    const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
    for (; n; n--, x++, y++)
        if (*x != *y || !*x)
            return *x < *y ? -1 : *x > *y;
    return 0;
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 0x20 : c; }

int __cdecl crt_strcmpi(const char *a, const char *b)
{
    int x, y;
    do {
        x = lower(*(const unsigned char *)a++);
        y = lower(*(const unsigned char *)b++);
    } while (x && x == y);
    return x < y ? -1 : x > y;
}

char *__cdecl crt_strncpy(char *d, const char *s, size_t n)
{
    char *r = d;
    for (; n && *s; n--)
        *d++ = *s++;
    for (; n; n--)
        *d++ = 0;
    return r;
}

char *__cdecl crt_strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c)
            return (char *)s;
        if (!*s)
            return NULL;
    }
}

char *__cdecl crt_strstr(const char *s, const char *f)
{
    if (!*f)
        return (char *)s;
    for (; *s; s++) {
        const char *a = s, *b = f;
        while (*a && *a == *b)
            a++, b++;
        if (!*b)
            return (char *)s;
    }
    return NULL;
}

char *__cdecl crt_strpbrk(const char *s, const char *set)
{
    for (; *s; s++)
        if (crt_strchr(set, *s) && *s)
            return (char *)s;
    return NULL;
}

/* the original keeps its place per thread; only the main thread uses it */
char *__cdecl crt_strtok(char *s, const char *delim)
{
    static char *next;
    if (!s)
        s = next;
    if (!s)
        return NULL;
    while (*s && crt_strchr(delim, *s))
        s++;
    if (!*s) {
        next = s;
        return NULL;
    }
    char *tok = s;
    while (*s && !crt_strchr(delim, *s))
        s++;
    if (*s)
        *s++ = 0;
    next = s;
    return tok;
}

char *__cdecl crt_strrev(char *s)
{
    char *a = s, *b = s + crt_strlen(s);
    while (a < --b) {
        char t = *a;
        *a++ = *b;
        *b = t;
    }
    return s;
}

/* (its one caller never frees the copy) */
char *__cdecl crt_strdup(const char *s)
{
    char *d = plat_heap_alloc(crt_strlen(s) + 1, 0);
    return d ? crt_strcpy(d, s) : NULL;
}

int __cdecl crt_atoi(const char *s)
{
    while (*s == ' ' || (*s >= '\t' && *s <= '\r'))
        s++;
    int neg = *s == '-';
    if (*s == '-' || *s == '+')
        s++;
    uint32_t v = 0;
    while (*s >= '0' && *s <= '9')
        v = v * 10 + (uint32_t)(*s++ - '0');
    return (int)(neg ? 0u - v : v);
}

int __cdecl crt_isalpha(int c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ? 0x103 : 0; }

/* the conversions the game uses: d i u x X s c %, with - 0 + space flags, width and
 * precision (minimum digits for numbers, maximum characters for strings) */
int __cdecl crt_sprintf(char *out, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *o = out;
    while (*fmt) {
        if (*fmt != '%') {
            *o++ = *fmt++;
            continue;
        }
        fmt++;
        int left = 0, zero = 0, plus = 0, space = 0, width = 0, prec = -1;
        for (;; fmt++) {
            if (*fmt == '-')
                left = 1;
            else if (*fmt == '0')
                zero = 1;
            else if (*fmt == '+')
                plus = 1;
            else if (*fmt == ' ')
                space = 1;
            else if (*fmt != '#')
                break;
        }
        if (*fmt == '*') {
            width = va_arg(ap, int);
            fmt++;
        } else
            while (*fmt >= '0' && *fmt <= '9')
                width = width * 10 + (*fmt++ - '0');
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            if (*fmt == '*') {
                prec = va_arg(ap, int);
                fmt++;
            } else
                while (*fmt >= '0' && *fmt <= '9')
                    prec = prec * 10 + (*fmt++ - '0');
        }
        while (*fmt == 'h' || *fmt == 'l')
            fmt++;
        char c = *fmt ? *fmt++ : 0, digits[16], sign = 0;
        const char *body = digits;
        int n = 0;
        if (c == 'd' || c == 'i' || c == 'u' || c == 'x' || c == 'X') {
            uint32_t v = va_arg(ap, uint32_t);
            if ((c == 'd' || c == 'i') && (int32_t)v < 0) {
                sign = '-';
                v = 0u - v;
            } else if (c == 'd' || c == 'i')
                sign = plus ? '+' : space ? ' ' : 0;
            uint32_t base = c == 'x' || c == 'X' ? 16 : 10;
            const char *hex = c == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            char rev[16];
            int k = 0;
            while (v) {
                rev[k++] = hex[v % base];
                v /= base;
            }
            if (prec < 0 && !k)
                rev[k++] = '0';
            while (k < prec)
                rev[k++] = '0';
            while (k)
                digits[n++] = rev[--k];
            if (prec >= 0)
                zero = 0;
        } else if (c == 's') {
            body = va_arg(ap, const char *);
            if (!body)
                body = "(null)";
            while (body[n] && (prec < 0 || n < prec))
                n++;
            zero = 0;
        } else if (c == 'c') {
            digits[n++] = (char)va_arg(ap, int);
            zero = 0;
        } else {
            digits[n++] = c;
            zero = 0;
        }
        int len = n + (sign != 0), pad = width > len ? width - len : 0;
        if (!left && !zero)
            while (pad--)
                *o++ = ' ';
        if (sign)
            *o++ = sign;
        if (!left && zero)
            while (pad-- > 0)
                *o++ = '0';
        for (int i = 0; i < n; i++)
            *o++ = body[i];
        if (left)
            while (pad-- > 0)
                *o++ = ' ';
    }
    *o = 0;
    va_end(ap);
    return (int)(o - out);
}

/* ---- sorting and searching ---- */

typedef int(__cdecl *compare_fn)(const void *, const void *);

static void swap_items(char *a, char *b, size_t width)
{
    if (a != b)
        while (width--) {
            char t = *a;
            *a++ = *b;
            *b++ = t;
        }
}

/* small partitions: the largest item to the end, repeatedly */
static void short_sort(char *lo, char *hi, size_t width, compare_fn comp)
{
    while (hi > lo) {
        char *max = lo;
        for (char *p = lo + width; p <= hi; p += width)
            if (comp(p, max) > 0)
                max = p;
        swap_items(max, hi, width);
        hi -= width;
    }
}

/* the original's quicksort: the middle item as the pivot (swapped to the front), up to 8
 * items by short_sort, the larger part kept on a stack */
void __cdecl crt_qsort(void *base, size_t num, size_t width, void *cmp)
{
    compare_fn comp = (compare_fn)cmp;
    char *lostk[30], *histk[30];
    int sp = 0;
    if (num < 2 || !width)
        return;
    char *lo = base, *hi = (char *)base + width * (num - 1);
    for (;;) {
        size_t size = (size_t)(hi - lo) / width + 1;
        if (size <= 8) {
            short_sort(lo, hi, width, comp);
        } else {
            char *mid = lo + (size / 2) * width;
            swap_items(mid, lo, width);
            char *loguy = lo, *higuy = hi + width;
            for (;;) {
                do
                    loguy += width;
                while (loguy <= hi && comp(loguy, lo) <= 0);
                do
                    higuy -= width;
                while (higuy > lo && comp(higuy, lo) >= 0);
                if (higuy < loguy)
                    break;
                swap_items(loguy, higuy, width);
            }
            swap_items(lo, higuy, width);
            if (higuy - 1 - lo >= hi - loguy) {
                if (lo + width < higuy) {
                    lostk[sp] = lo;
                    histk[sp] = higuy - width;
                    sp++;
                }
                if (loguy < hi) {
                    lo = loguy;
                    continue;
                }
            } else {
                if (loguy < hi) {
                    lostk[sp] = loguy;
                    histk[sp] = hi;
                    sp++;
                }
                if (lo + width < higuy) {
                    hi = higuy - width;
                    continue;
                }
            }
        }
        if (--sp < 0)
            return;
        lo = lostk[sp];
        hi = histk[sp];
    }
}

void *__cdecl crt_bsearch(const void *key, const void *base, size_t num, size_t width, void *cmp)
{
    compare_fn comp = (compare_fn)cmp;
    const char *lo = base, *hi = (const char *)base + (num - 1) * width;
    while (lo <= hi) {
        size_t half = num / 2;
        if (half) {
            const char *mid = lo + (num & 1 ? half : half - 1) * width;
            int r = comp(key, mid);
            if (!r)
                return (void *)mid;
            if (r < 0) {
                hi = mid - width;
                num = num & 1 ? half : half - 1;
            } else {
                lo = mid + width;
                num = half;
            }
        } else if (num) {
            return comp(key, lo) ? NULL : (void *)lo;
        } else {
            break;
        }
    }
    return NULL;
}

/* ---- files ---- */

typedef struct {
    PlatFile h;
    int used, append, eof, have_back;
    int back;
    uint32_t pos, len;
    unsigned char buf[4096];
} IsoFile;

static IsoFile g_files[20]; /* slots 0-2 stand for stdin, stdout and stderr, never handed out */

void *__cdecl crt_fopen(const char *name, const char *mode)
{
    uint32_t access = 0;
    int create = 0, append = 0;
    switch (mode[0]) {
    case 'r':
        access = PLAT_READ;
        create = PLAT_OPEN_EXISTING;
        break;
    case 'w':
        access = PLAT_WRITE;
        create = PLAT_CREATE_ALWAYS;
        break;
    case 'a':
        access = PLAT_WRITE;
        create = PLAT_OPEN_ALWAYS;
        append = 1;
        break;
    default:
        return NULL;
    }
    for (const char *m = mode + 1; *m; m++)
        if (*m == '+')
            access = PLAT_READ | PLAT_WRITE;
    for (int i = 3; i < 20; i++) {
        IsoFile *f = &g_files[i];
        if (f->used)
            continue;
        PlatFile h = plat_file_open(name, access | PLAT_SHARE_READ | PLAT_SHARE_WRITE, create);
        if (!h)
            return NULL;
        f->h = h;
        f->used = 1;
        f->append = append;
        f->eof = f->have_back = 0;
        f->pos = f->len = 0;
        return f;
    }
    return NULL;
}

int __cdecl crt_fclose(void *p)
{
    IsoFile *f = p;
    if (!f || !f->used)
        return -1;
    plat_file_close(f->h);
    f->used = 0;
    return 0;
}

/* one byte as stored, or -1 */
static int raw_byte(IsoFile *f)
{
    if (f->pos == f->len) {
        if (!plat_file_read(f->h, f->buf, sizeof f->buf, &f->len) || !f->len) {
            f->len = f->pos = 0;
            return -1;
        }
        f->pos = 0;
    }
    return f->buf[f->pos++];
}

/* one character in text mode: CR LF reads as LF, Ctrl-Z ends the file */
static int text_char(IsoFile *f)
{
    if (f->eof)
        return -1;
    int c;
    if (f->have_back) {
        f->have_back = 0;
        c = f->back;
    } else {
        c = raw_byte(f);
    }
    if (c == 0x1a || c < 0) {
        f->eof = 1;
        return -1;
    }
    if (c == '\r') {
        int n = raw_byte(f);
        if (n == '\n')
            return '\n';
        if (n >= 0) {
            f->back = n;
            f->have_back = 1;
        }
    }
    return c;
}

char *__cdecl crt_fgets(char *buf, int n, void *p)
{
    IsoFile *f = p;
    if (!f || !f->used || n <= 0)
        return NULL;
    int i = 0;
    while (i < n - 1) {
        int c = text_char(f);
        if (c < 0)
            break;
        buf[i++] = (char)c;
        if (c == '\n')
            break;
    }
    if (!i)
        return NULL;
    buf[i] = 0;
    return buf;
}

/* (the original reads the C library's end-of-file flag in the FILE itself) */
int __cdecl crt_feof(void *p)
{
    IsoFile *f = p;
    return f && f->used && f->eof;
}

int __cdecl crt_fputs(const char *s, void *p)
{
    IsoFile *f = p;
    if (!f || !f->used)
        return -1;
    if (f->append)
        plat_file_seek(f->h, 0, PLAT_SEEK_END);
    for (; *s; s++) {
        uint32_t done;
        if (*s == '\n' ? !plat_file_write(f->h, "\r\n", 2, &done) : !plat_file_write(f->h, s, 1, &done))
            return -1;
    }
    return 0;
}

int __cdecl crt_fseek(void *p, long off, int whence)
{
    IsoFile *f = p;
    if (!f || !f->used || whence < 0 || whence > 2)
        return -1;
    f->pos = f->len = 0;
    f->eof = f->have_back = 0;
    return plat_file_seek(f->h, off, whence) == 0xffffffffu ? -1 : 0;
}

int __cdecl crt_access(const char *name, int mode)
{
    uint32_t a = plat_file_attributes(name);
    if (a == PLAT_ATTR_NONE)
        return -1;
    if ((mode & 2) && (a & PLAT_ATTR_READONLY))
        return -1;
    return 0;
}

/* ---- time and threads ---- */

int32_t __cdecl crt_time(int32_t *t)
{
    int32_t now = plat_unix_time();
    if (t)
        *t = now;
    return now;
}

uintptr_t __cdecl crt_beginthreadex(void *security, unsigned stack, void *start, void *arg, unsigned flags,
                                    unsigned *id)
{
    (void)security, (void)stack, (void)flags; /* the game passes none */
    if (id)
        *id = 0;
    return (uintptr_t)plat_thread_start((PlatThreadFn)start, arg);
}

void __cdecl crt_endthreadex(unsigned code) { plat_thread_exit(code); }
