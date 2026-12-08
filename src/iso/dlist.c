/* The game logic, 0x100c9cf0-0x100ca41e: a doubly linked list library (the terrain analysis
 * and the AI use it) and the AI process exports. A list is {count, first, last}; a node is
 * {next, prev, free function} followed by its data, and the functions hand out pointers to
 * the data (node + 0xc). Memory comes from GlobalAlloc(GPTR). */
#include "iso_core.h"
#include "dlist.h"
#include "aitick.h"
#include "crt.h"
#include "platform.h"

#define NODE(data) ((uint8_t *)(data) - 0xc)
#define NEXT(n) PP(uint8_t *, n, 0)
#define NEXT_SET(n, v_) PP_SET(uint8_t *, n, 0, v_)
#define PREV(n) PP(uint8_t *, n, 4)
#define PREV_SET(n, v_) PP_SET(uint8_t *, n, 4, v_)
#define FIRST(l) PP(uint8_t *, l, 4)
#define FIRST_SET(l, v_) PP_SET(uint8_t *, l, 4, v_)
#define LAST(l) PP(uint8_t *, l, 8)
#define LAST_SET(l, v_) PP_SET(uint8_t *, l, 8, v_)
#define COUNT(l) P(int32_t, l, 0)
#define orig_memcpy memcpy

/* The original calls the free and visit functions without cleaning the stack after them,
 * so they may be cdecl or stdcall: these call them in a frame of their own that restores
 * the stack either way. */
int __cdecl dlist_call1(void *fn, void *a);
int __cdecl dlist_call3(void *fn, void *a, void *b, void *c);
#if UINTPTR_MAX == 0xffffffffu
__asm__(".text\n"
        ASM_SYM("dlist_call1") ":\n"
        "\tpushl %ebp\n\tmovl %esp, %ebp\n"
        "\tpushl 12(%ebp)\n\tcall *8(%ebp)\n"
        "\tleave\n\tret\n"
        ASM_SYM("dlist_call3") ":\n"
        "\tpushl %ebp\n\tmovl %esp, %ebp\n"
        "\tpushl 20(%ebp)\n\tpushl 16(%ebp)\n\tpushl 12(%ebp)\n\tcall *8(%ebp)\n"
        "\tleave\n\tret\n");
#else
/* (64-bit: only our own functions are called, which keep to the convention) */
int __cdecl dlist_call1(void *fn, void *a) { return ((int (*)(void *))fn)(a); }
int __cdecl dlist_call3(void *fn, void *a, void *b, void *c) { return ((int (*)(void *, void *, void *))fn)(a, b, c); }
#endif

/* 0x100c9d89: links node `n` into list `l`: `where` 0 at the front, 1 at the back,
 * otherwise after the node of data `where` */
void __cdecl dlist_link(uint8_t *l, uint8_t *n, uintptr_t where)
{
    if (!FIRST(l)) {
        PREV_SET(n, 0);
        FIRST_SET(l, n);
        LAST_SET(l, n);
    } else if (where == 0) {
        NEXT_SET(n, FIRST(l));
        PREV_SET(n, 0);
        PREV_SET(FIRST(l), n);
        FIRST_SET(l, n);
    } else if (where == 1) {
        NEXT_SET(n, 0);
        PREV_SET(n, LAST(l));
        NEXT_SET(LAST(l), n);
        LAST_SET(l, n);
    } else {
        uint8_t *after = NODE(where);
        NEXT_SET(n, NEXT(after));
        PREV_SET(n, after);
        NEXT_SET(after, n);
        if (NEXT(n))
            PREV_SET(NEXT(n), n);
        else
            LAST_SET(l, n);
    }
}

/* 0x100c9cf0: a new node of `size` bytes in list `l` (where: see dlist_link), filled from
 * `src` or with zeros, and with free function `free_fn`; its data, or 0 */
void *__cdecl dlist_add(uint8_t *l, uintptr_t where, uint32_t size, const void *src, void *free_fn)
{
    uint8_t *n = plat_heap_alloc(size + 0xc, 1);
    if (!n)
        return 0;
    COUNT(l)++;
    dlist_link(l, n, where);
    PP_SET(void *, n, 8, free_fn);
    uint8_t *data = n + 0xc;
    if (src)
        orig_memcpy(data, src, size);
    else
        memset(data, 0, size);
    return data;
}

/* 0x100c9e84: empties list `l`, calling each node's free function */
void __cdecl dlist_clear(uint8_t *l)
{
    uint8_t *n;
    while ((n = FIRST(l))) {
        if (PP(void *, n, 8))
            dlist_call1(PP(void *, n, 8), n + 0xc);
        FIRST_SET(l, NEXT(n));
        if (FIRST(l))
            PREV_SET(FIRST(l), 0);
        plat_heap_free(n);
        COUNT(l)--;
    }
}

/* 0x100c9f52: takes node `n` out of list `l` */
void __cdecl dlist_unlink(uint8_t *l, uint8_t *n)
{
    if (FIRST(l) == n) {
        if (NEXT(n))
            PREV_SET(NEXT(n), 0);
        else
            LAST_SET(l, 0);
        FIRST_SET(l, NEXT(n));
    } else if (LAST(l) == n) {
        NEXT_SET(PREV(n), 0);
        LAST_SET(l, PREV(n));
    } else {
        PREV_SET(NEXT(n), PREV(n));
        NEXT_SET(PREV(n), NEXT(n));
    }
}

/* 0x100c9efd: removes the node of data `data` from list `l` and frees it */
void __cdecl dlist_remove(uint8_t *l, void *data)
{
    uint8_t *n = NODE(data);
    dlist_unlink(l, n);
    if (PP(void *, n, 8))
        dlist_call1(PP(void *, n, 8), n + 0xc);
    plat_heap_free(n);
    COUNT(l)--;
}

/* 0x100c9fef: calls `fn(l, data, arg)` for each node until it returns 0 */
void __cdecl dlist_each(uint8_t *l, void *fn, void *arg)
{
    if (!fn)
        return;
    for (uint8_t *n = FIRST(l), *next; n; n = next) {
        next = NEXT(n);
        if (!dlist_call3(fn, l, n + 0xc, arg))
            return;
    }
}

/* 0x100ca056: whether `data` is in list `l` */
int32_t __cdecl dlist_contains(uint8_t *l, void *data)
{
    for (uint8_t *n = FIRST(l); n; n = NEXT(n))
        if (n + 0xc == data)
            return 1;
    return 0;
}

/* 0x100ca0a9 */
void *__cdecl dlist_first(uint8_t *l)
{
    return FIRST(l) ? FIRST(l) + 0xc : 0;
}

/* 0x100ca0e4 */
void *__cdecl dlist_last(uint8_t *l)
{
    return LAST(l) ? LAST(l) + 0xc : 0;
}

/* 0x100ca11f: moves the node of data `data` (where: see dlist_link; nothing when it is
 * there already) */
void __cdecl dlist_move(uint8_t *l, void *data, uintptr_t where)
{
    uint8_t *n = NODE(data);
    if (where == 0) {
        if (FIRST(l) == n)
            return;
    } else if (where == 1) {
        if (LAST(l) == n)
            return;
    } else if (PREV(n) == NODE(where) || where == (uintptr_t)data) {
        return;
    }
    dlist_unlink(l, n);
    dlist_link(l, n, where);
}

/* 0x100ca1c8: the data after `data` (0: the first), or 0 */
void *__cdecl dlist_next(uint8_t *l, void *data)
{
    if (!data)
        return dlist_first(l);
    uint8_t *n = NODE(data);
    return NEXT(n) ? NEXT(n) + 0xc : 0;
}

/* 0x100ca225: the data before `data` (0: the last), or 0 */
void *__cdecl dlist_prev(uint8_t *l, void *data)
{
    if (!data)
        return dlist_last(l);
    uint8_t *n = NODE(data);
    return PREV(n) ? PREV(n) + 0xc : 0;
}

/* 0x100ca284 */
int32_t __cdecl dlist_count(uint8_t *l)
{
    return COUNT(l);
}

/* (0x100ca299 and 0x100ca2a9 are empty functions, left original) */

/* 0x100ca2b9: a new empty list, or 0 */
void *__cdecl dlist_new(void)
{
    uint8_t *l = plat_heap_alloc(0x10, 1);
    if (!l)
        return 0;
    COUNT(l) = 0;
    FIRST_SET(l, 0);
    LAST_SET(l, 0);
    return l;
}

/* 0x100ca30a */
void __cdecl dlist_free(uint8_t *l)
{
    if (!l)
        return;
    dlist_clear(l);
    plat_heap_free(l);
}

/* ---- the AI process exports ---- */


/* 0x100ca340: the AI runs every 30 ticks from now on */
int32_t __stdcall IsoInitAIProcessC(uint8_t *iso)
{
    g_iso_SET(iso);
    I(int32_t, 0xd837) = 0x1e;
    I(uint32_t, 0xd83b) = iso_time_ms();
    return 1;
}

/* 0x100ca380 */
void __stdcall IsoStopAIProcessC(uint8_t *iso)
{
    g_iso_SET(iso);
    I(int32_t, 0xd837) = 0;
}

/* 0x100ca3a9: one AI turn, unless the game is paused (+0x17e) or minimised (+0x180) */
void __stdcall IsoAILoopC(uint8_t *iso)
{
    g_iso_SET(iso);
    if (!I(uint8_t, 0x17e) && !I(uint8_t, 0x180))
        ai_tick();
}

/* 0x100ca3f7 */
void __stdcall IsoSetAIDelayC(uint8_t *iso, int32_t delay)
{
    g_iso_SET(iso);
    I(int32_t, 0xd837) = delay;
}
