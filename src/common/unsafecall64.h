/* orig_call2_unsafe and orig_stdcall_unsafe on 64-bit (step 3c): on 32-bit they are assembly
 * that calls a stdcall callback which may change EBX, ESI or EDI or remove the wrong number
 * of arguments. On 64-bit only our own code is called, so a plain call does; each 4-byte
 * argument is widened (zero-extended: pointers are below 4 GB). Included by the one file of
 * each module that defines them. */
#include <stdint.h>

void plat_debug_print(const char *s);

#define UNSAFE_MAX 20 /* (more than any function the scripts or the engine call takes) */
#define U8 uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t
typedef uint32_t (*UnsafeFn)(U8, U8, uintptr_t, uintptr_t, uintptr_t, uintptr_t);
#undef U8

uint32_t __cdecl orig_stdcall_unsafe(void *fn, uint32_t n, const uint32_t *args)
{
    uintptr_t a[UNSAFE_MAX] = {0};
    if (n > UNSAFE_MAX) {
        plat_debug_print("orig_stdcall_unsafe: too many arguments\n");
        __builtin_trap();
    }
    for (uint32_t i = 0; i < n; i++)
        a[i] = args[i];
    /* (the extra arguments are ignored by a callee that takes fewer) */
    return ((UnsafeFn)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], a[12], a[13],
                          a[14], a[15], a[16], a[17], a[18], a[19]);
}

uint32_t __cdecl orig_call2_unsafe(void *fn, uint32_t a, uint32_t b)
{
    return ((uint32_t(*)(uintptr_t, uintptr_t))fn)(a, b);
}
