/* Pointer fields of the original's layouts: 4 bytes on every build (step 3c,
 * docs/STEP3C_64BIT.md).
 *
 * The game state, the records and the original's globals keep the original's layout, where
 * a pointer takes 4 bytes. A 64-bit build keeps everything such a field can point to below
 * 4 GB (the heap, the mapped originals, our code), and reads and writes the fields through
 * these accessors, which widen on reading and check on writing:
 *
 *   IP(T *, off)            the pointer field at `off` of the game state (I)
 *   IP_SET(T *, off, v)     stores pointer `v` there
 *   IPA(T *, off, i)        element `i` of the array of 4-byte pointers that field points to
 *   IPA_SET(T *, off, i, v)
 *   PP(T *, p, off), PP_SET(T *, p, off, v), PPA(T *, p, off, i), PPA_SET(T *, p, off, i, v)
 *                           the same in a record (P)
 *   GP(T *, addr), GP_SET(T *, addr, v)   the original's globals (G)
 *   RP, HP (and _SET, RPA, HPA)           the engine's globals (R) and display state (H)
 *
 * On a 32-bit build they are the plain accesses, with the same types (so the same aliasing
 * rules), and compile to the same code as before.
 * On a 64-bit build a read is not an lvalue, so an assignment through one doesn't compile;
 * a _SET gives the pointer stored, as an assignment does. */
#ifndef DOM_PTR32_H
#define DOM_PTR32_H

#include <stdint.h>

#if UINTPTR_MAX > 0xffffffffu
#define DOM_PTR32_WIDE 1

void ptr32_fail(const void *p); /* a pointer above 4 GB stored in a 4-byte field: stops */

static inline void *ptr32_get(uint32_t v)
{
    return (void *)(uintptr_t)v;
}

static inline uint32_t ptr32_put(const void *p)
{
    uintptr_t v = (uintptr_t)p;
    if (v >> 32)
        ptr32_fail(p);
    return (uint32_t)v;
}

#define IP(type, off) ((type)ptr32_get(I(uint32_t, off)))
#define IP_SET(type, off, v) ((type)ptr32_get(I(uint32_t, off) = ptr32_put((const void *)(type)(v))))
#define IPA(type, off, i) ((type)ptr32_get(((uint32_t *)ptr32_get(I(uint32_t, off)))[i]))
#define IPA_SET(type, off, i, v) ((type)ptr32_get(((uint32_t *)ptr32_get(I(uint32_t, off)))[i] = ptr32_put((const void *)(type)(v))))
#define PP(type, p, off) ((type)ptr32_get(P(uint32_t, p, off)))
#define PP_SET(type, p, off, v) ((type)ptr32_get(P(uint32_t, p, off) = ptr32_put((const void *)(type)(v))))
#define PPA(type, p, off, i) ((type)ptr32_get(((uint32_t *)ptr32_get(P(uint32_t, p, off)))[i]))
#define PPA_SET(type, p, off, i, v) ((type)ptr32_get(((uint32_t *)ptr32_get(P(uint32_t, p, off)))[i] = ptr32_put((const void *)(type)(v))))
#define GP(type, addr) ((type)ptr32_get(G(uint32_t, addr)))
#define GP_SET(type, addr, v) ((type)ptr32_get(G(uint32_t, addr) = ptr32_put((const void *)(type)(v))))
#define RP(type, off) ((type)ptr32_get(R(uint32_t, off)))
#define RP_SET(type, off, v) ((type)ptr32_get(R(uint32_t, off) = ptr32_put((const void *)(type)(v))))
#define RPA(type, off, i) ((type)ptr32_get(((uint32_t *)ptr32_get(R(uint32_t, off)))[i]))
#define RPA_SET(type, off, i, v) ((type)ptr32_get(((uint32_t *)ptr32_get(R(uint32_t, off)))[i] = ptr32_put((const void *)(type)(v))))
#define HP(type, off) ((type)ptr32_get(H(uint32_t, off)))
#define HP_SET(type, off, v) ((type)ptr32_get(H(uint32_t, off) = ptr32_put((const void *)(type)(v))))
#define HPA(type, off, i) ((type)ptr32_get(((uint32_t *)ptr32_get(H(uint32_t, off)))[i]))
#define HPA_SET(type, off, i, v) ((type)ptr32_get(((uint32_t *)ptr32_get(H(uint32_t, off)))[i] = ptr32_put((const void *)(type)(v))))

#else

#define IP(type, off) I(type, off)
#define IP_SET(type, off, v) (I(type, off) = (v))
#define IPA(type, off, i) I(type *, off)[i]
#define IPA_SET(type, off, i, v) (I(type *, off)[i] = (v))
#define PP(type, p, off) P(type, p, off)
#define PP_SET(type, p, off, v) (P(type, p, off) = (v))
#define PPA(type, p, off, i) P(type *, p, off)[i]
#define PPA_SET(type, p, off, i, v) (P(type *, p, off)[i] = (v))
#define GP(type, addr) G(type, addr)
#define GP_SET(type, addr, v) (G(type, addr) = (v))
#define RP(type, off) R(type, off)
#define RP_SET(type, off, v) (R(type, off) = (v))
#define RPA(type, off, i) R(type *, off)[i]
#define RPA_SET(type, off, i, v) (R(type *, off)[i] = (v))
#define HP(type, off) H(type, off)
#define HP_SET(type, off, v) (H(type, off) = (v))
#define HPA(type, off, i) H(type *, off)[i]
#define HPA_SET(type, off, i, v) (H(type *, off)[i] = (v))

#endif

#endif
