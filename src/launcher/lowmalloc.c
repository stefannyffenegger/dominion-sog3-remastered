/* 64-bit Linux (step 3c): every allocation of the process below 1 GB, where the game's 4-byte
 * fields reach (ptr32.h). The C library's malloc grows its heap with brk, and the kernel starts
 * that anywhere in the first gigabyte after the program: when the start falls just below one of
 * our low mappings (an original module's image at its base, the low stacks near 1 GB) the heap
 * runs into it and malloc goes on above 4 GB. So the process's malloc is Doug Lea's
 * (dlmalloc/malloc.c, MIT-0), on a range of its own, reserved at the first allocation and used
 * from the bottom up: [272 MB, 1 GB), above the original modules' images at 256 MB and below
 * where the kernel puts the low stacks (MAP_32BIT: 1 to 2 GB). Not above 2 GB: the original
 * never had a pointer there, and some of its code takes one as a signed number. It replaces
 * malloc, free and the rest for the C library and every shared library too (the program exports
 * them). */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define LOW_HEAP_BASE ((char *)0x11000000ul)
#define LOW_HEAP_SIZE (0x40000000ul - 0x11000000ul)

static char *g_low_brk;

/* sbrk on the reserved range (dlmalloc calls it under its lock) */
static void *low_morecore(ptrdiff_t n)
{
    if (!g_low_brk) {
        void *p = mmap(LOW_HEAP_BASE, LOW_HEAP_SIZE, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
        if (p != LOW_HEAP_BASE) {
            static const char m[] = "no room for the heap at 272 MB\n";
            (void)!write(2, m, sizeof m - 1);
            abort();
        }
        g_low_brk = LOW_HEAP_BASE;
    }
    char *old = g_low_brk;
    if (n > 0 && (size_t)n > LOW_HEAP_SIZE - (size_t)(old - LOW_HEAP_BASE)) {
        static const char m[] = "the heap below 1 GB is full\n";
        (void)!write(2, m, sizeof m - 1);
        errno = ENOMEM;
        return (void *)-1;
    }
    if (n < 0) {
        if ((size_t)-n > (size_t)(old - LOW_HEAP_BASE))
            return (void *)-1;
        /* (dlmalloc gives back whole pages: their memory goes back to the system) */
        madvise(old + n, (size_t)-n, MADV_DONTNEED);
    }
    g_low_brk = old + n;
    return old;
}

#define MORECORE low_morecore
#define MORECORE_CONTIGUOUS 1
#define HAVE_MMAP 0
#define HAVE_MREMAP 0
#define USE_LOCKS 1
#define USE_SPIN_LOCKS 0 /* (pthread mutexes: many threads allocate, the renderer's among them) */
#define DEFAULT_GRANULARITY ((size_t)1 << 20)
#define NO_MALLINFO 1
#define NO_MALLOC_STATS 1
#define LACKS_SYS_MMAN_H 0
#include "dlmalloc/malloc.c"

/* what C11 and glibc add, on the same heap */
void *aligned_alloc(size_t align, size_t size) { return memalign(align, size); }
void *__libc_memalign(size_t align, size_t size) { return memalign(align, size); }
void *reallocarray(void *p, size_t n, size_t size)
{
    size_t total;
    if (__builtin_mul_overflow(n, size, &total)) {
        errno = ENOMEM;
        return NULL;
    }
    return realloc(p, total);
}
