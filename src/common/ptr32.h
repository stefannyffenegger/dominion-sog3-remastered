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
 *   SP(T *, base, off) (and _SET, SPA, SPA_SET)
 *                           the same at `base` + `off`, for the engine files' own
 *                           accessors (S, F, C, HS: *(T *)((uint8_t *)base + off))
 *   PTR32_OFF(x)            an offset computed in 32 bits, as a signed value on 64-bit (a
 *                           "negative" unsigned offset wraps on 32-bit only); the
 *                           accessors use it
 *   X87_FLOAT, X87_DOUBLE   the return type of a function returning a float or double:
 *                           long double on 64-bit, so the result stays in st(0) unrounded
 *                           as on 32-bit (the 64-bit ABI rounds it into xmm0)
 *   PTR32_VAL(p)            pointer p as a 4-byte value (checked on 64-bit)
 *   PTR32_T(T *) f;         a named structure's 4-byte pointer member f; set it with
 *                           PTR32_INIT(p) (in an initializer too), read it with
 *                           PTR32_GET(T *, s->f)
 *   PTR32_AT(T *, base, i), PTR32_AT_SET(T *, base, i, v)
 *                           element i of an array of 4-byte pointers at `base`
 *                           (((T **)base)[i] and *(T **)base in the 32-bit code)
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
#define PTR32_OFF(x) ((int32_t)(x)) /* an offset in 32-bit arithmetic, as the original meant it */
#define X87_FLOAT long double /* a float result as the 32-bit code has it: in st(0), unrounded */
#define X87_DOUBLE long double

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
#define PTR32_AT(type, base, i) ((type)ptr32_get(((const uint32_t *)(base))[i]))
#define PTR32_AT_SET(type, base, i, v) ((type)ptr32_get(((uint32_t *)(base))[i] = ptr32_put((const void *)(type)(v))))
#define SP(type, base, off) ((type)ptr32_get(*(const uint32_t *)((const uint8_t *)(base) + PTR32_OFF(off))))
#define SP_SET(type, base, off, v) ((type)ptr32_get(*(uint32_t *)((uint8_t *)(base) + PTR32_OFF(off)) = ptr32_put((const void *)(type)(v))))
#define SPA(type, base, off, i) ((type)ptr32_get(((const uint32_t *)ptr32_get(*(const uint32_t *)((const uint8_t *)(base) + PTR32_OFF(off))))[i]))
#define SPA_SET(type, base, off, i, v) ((type)ptr32_get(((uint32_t *)ptr32_get(*(const uint32_t *)((const uint8_t *)(base) + PTR32_OFF(off))))[i] = ptr32_put((const void *)(type)(v))))
#define PTR32_VAL(p) ptr32_put((const void *)(p))
#define PTR32_T(type) uint32_t
#define PTR32_INIT(p) ptr32_put((const void *)(p))
#define PTR32_GET(type, field) ((type)ptr32_get(field))
#define RP(type, off) ((type)ptr32_get(R(uint32_t, off)))
#define RP_SET(type, off, v) ((type)ptr32_get(R(uint32_t, off) = ptr32_put((const void *)(type)(v))))
#define RPA(type, off, i) ((type)ptr32_get(((uint32_t *)ptr32_get(R(uint32_t, off)))[i]))
#define RPA_SET(type, off, i, v) ((type)ptr32_get(((uint32_t *)ptr32_get(R(uint32_t, off)))[i] = ptr32_put((const void *)(type)(v))))
#define HP(type, off) ((type)ptr32_get(H(uint32_t, off)))
#define HP_SET(type, off, v) ((type)ptr32_get(H(uint32_t, off) = ptr32_put((const void *)(type)(v))))
#define HPA(type, off, i) ((type)ptr32_get(((uint32_t *)ptr32_get(H(uint32_t, off)))[i]))
#define HPA_SET(type, off, i, v) ((type)ptr32_get(((uint32_t *)ptr32_get(H(uint32_t, off)))[i] = ptr32_put((const void *)(type)(v))))

#else

#define PTR32_OFF(x) (x)
#define X87_FLOAT float
#define X87_DOUBLE double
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
#define PTR32_AT(type, base, i) ((type *)(base))[i]
#define PTR32_AT_SET(type, base, i, v) (((type *)(base))[i] = (v))
#define SP(type, base, off) (*(type *)((uint8_t *)(base) + PTR32_OFF(off)))
#define SP_SET(type, base, off, v) (*(type *)((uint8_t *)(base) + PTR32_OFF(off)) = (v))
#define SPA(type, base, off, i) (*(type **)((uint8_t *)(base) + PTR32_OFF(off)))[i]
#define SPA_SET(type, base, off, i, v) ((*(type **)((uint8_t *)(base) + PTR32_OFF(off)))[i] = (v))
#define PTR32_VAL(p) ((uint32_t)(uintptr_t)(p))
#define PTR32_T(type) type
#define PTR32_INIT(p) (p)
#define PTR32_GET(type, field) ((type)(field))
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
