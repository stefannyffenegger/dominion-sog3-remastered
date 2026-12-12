/* The sprite engine's sprite objects: creating, listing, animating, bounds, getters and
 * setters, picking, levels, scroll positions. Rewritten from the original (0x1004d270-0x100510f0).
 *
 * A sprite is a 0xf4-byte block (fields at the original's offsets, S()). Sprites sit in
 * two doubly linked lists between two sentinels created with the first sprite:
 *  - by drawing level (prev at +0, next at +4), head hsl[0] (level -90000), tail hsl[1]
 *    (level 90000);
 *  - the animation list (prev +8, next +0xc) that SpriteAnimate walks, in the same order.
 * The sprite engine's state (HSL) is shared with code not rewritten yet (H()). */
#include "orig.h"
#include "blit.h"
#define intersect_rect(o, a, b) rect_intersect((int32_t *)(o), (const int32_t *)(a), (const int32_t *)(b))
#define union_rect(o, a, b) rect_union((int32_t *)(o), (const int32_t *)(a), (const int32_t *)(b))
#include "draw.h"
#include "spritelib.h"
#include "sprite.h"
#include "display.h"
#include "view.h"
#include "queue.h"
#include "utils.h"
#include "platform.h"
#include "strfmt.h"

#define g_hsl GP(uint8_t *, 0x10089e24)
#define g_hsl_SET(v_) GP_SET(uint8_t *, 0x10089e24, v_)
#define H(type, off) (*(type *)(g_hsl + PTR32_OFF(off)))
#define S(type, s, off) (*(type *)((uint8_t *)(s) + PTR32_OFF(off)))

/* HSL fields */
#define HSL_HEAD 0x000         /* level list sentinels */
#define HSL_TAIL 0x004
#define HSL_CURRENT 0x008      /* SpriteAnimate's position in the animation list */
#define HSL_TOPMOST 0x00c
#define HSL_DONE_PROC 0x014    /* proc(sprite, arg): animation step finished */
#define HSL_DONE_ARG 0x018
#define HSL_SERVICE 0x024      /* proc(arg), called between sprites */
#define HSL_PAINT_HOOK 0x028
#define HSL_PAINT_HOOK_ARG 0x45c
#define HSL_SERVICE_ARG 0x460
#define HSL_DC 0x468
#define HSL_HWND 0x470
#define HSL_SCROLLABLE 0x474
#define HSL_COMPOSE 0x478
#define HSL_IFACE 0x47c
#define HSL_SCROLL_MARGINS_ALT 0x480 /* if set: a block with other scroll margins at +0x5c */
#define HSL_DELAYS 0x484       /* delay table for queue waits */
#define HSL_ANIMATING 0x89c
#define HSL_COUNT 0x8c4        /* sprites, not counting the sentinels */
#define HSL_ANIMATED 0x8c8     /* sprites visited by the last SpriteAnimate */
#define HSL_SCROLL_X 0x8d4
#define HSL_WIDTH 0x8a4
#define HSL_HEIGHT 0x8a8
#define HSL_SCROLL_Y 0x8d8
#define HSL_AUX_SCROLL 0x8dc  /* x, y */
#define HSL_SCROLL_MARGINS 0x8e4
#define HSL_VIEW 0x8f4        /* rect */
#define HSL_SCROLL_CLIP 0x914 /* rect */
#define HSL_VIEW_BOTTOM 0x920
#define HSL_SCROLL_BOX 0x934  /* rect */
#define HSL_NO_SEND_MSG 0x944
#define HSL_DIRECTDRAW 0x954
#define HSL_DEFAULT_MERGE 0x9f8
#define HSL_SYNC 0xa04
#define HSL_QUALITY_B74 0xb74
#define HSL_QUALITY_B7C 0xb7c
#define HSL_B5C 0xb5c
#define HSL_IFACE_ON 0xb68

/* sprite fields */
#define SP_PREV 0x00
#define SP_NEXT 0x04
#define SP_APREV 0x08
#define SP_ANEXT 0x0c
#define SP_NO_MSGS 0x10    /* not in the animation list */
#define SP_BITMAP 0x18     /* current cel */
#define SP_1C 0x1c
#define SP_PARTS 0x20      /* composed sprites: 0x14 bytes each */
#define SP_CELS 0x24       /* cel table (bitmaps or resource ids) */
#define SP_QUEUE 0x28      /* script queue: start, current, end */
#define SP_QUEUE_CUR 0x2c
#define SP_QUEUE_END 0x30
#define SP_INFO 0x34       /* 0x4a-byte block */
#define SP_DISPLAY_ARG 0x38
#define SP_X 0x3c
#define SP_Y 0x40
#define SP_RECT 0x44       /* bounds */
#define SP_OLD_RECT 0x54
#define SP_NEXT_STEP 0x64
#define SP_NEXT_MOVE 0x68
#define SP_SPEED 0x6c
#define SP_MOTION 0x70
#define SP_SHOWN_CEL 0x74
#define SP_LAST 0x78
#define SP_FLIP_X 0x7c     /* byte */
#define SP_FLIP_Y 0x7d     /* byte */
#define SP_CEL 0x80
#define SP_FIRST 0x88
#define SP_NCELS 0x8c
#define SP_NPARTS 0x90
#define SP_ID 0x94
#define SP_LEVEL 0x98
#define SP_PICK_BOUNDS 0xa0 /* picked anywhere in its bounds */
#define SP_BREAK_LOOPS 0xa4
#define SP_CALLBACK 0xac
#define SP_CLIPPED 0xb0
#define SP_ENABLED 0xb8
#define SP_EXTERNAL_DRAW 0xbc
#define SP_FORWARD 0xc0
#define SP_MOVED 0xc4      /* new bounds overlap the old ones */
#define SP_CC 0xcc
#define SP_PAUSED 0xd0
#define SP_PRIORITY 0xd4
#define SP_LOOPS 0xd8      /* more than one cel to animate */
#define SP_POSITIONED 0xdc
#define SP_SCROLLS 0xe4
#define SP_UPDATED 0xe8
#define SP_VISIBLE 0xec
#define SP_MERGE 0xf0
#define SP_SIZE 0xf4
#define INFO_CLIP_BOX 0x08
#define INFO_DISPLAY_PROC 0x1c
#define INFO_BOUNDS_PROC 0x24
#define INFO_COLOR_MAP 0x28
#define INFO_EXT_OFFSETS 0x34
#define INFO_FLIP 0x40      /* flip waiting for the sprite to be positioned */
#define INFO_PICK_MODE 0x44 /* 1 pickable when hidden, 2 never */
#define INFO_PAUSED_AT 0x18
#define INFO_USER 0x20
#define INFO_EXTRA_ID 0x38
#define INFO_SIZE 0x4a

#define MAX_SPRITES 4000

/* original functions not rewritten yet */
/* pixel test of a bitmap: > 3 is a drawn pixel */

typedef uint32_t(__stdcall *DoneProc)(uint8_t *, uint32_t);
typedef void(__stdcall *SpriteServiceFn)(uint32_t);
typedef void(__stdcall *BoundsProc)(uint8_t *, uint8_t *, RECT *);


/* ---- lists ---- */

/* 0 if s is a sprite of the list, -1 if not */
int __stdcall sprite_check(uint8_t *s)
{
    if (s)
        for (uint8_t *p = SP(uint8_t *, HP(uint8_t *, HSL_HEAD), SP_NEXT); p != HP(uint8_t *, HSL_TAIL);
             p = SP(uint8_t *, p, SP_NEXT))
            if (p == s)
                return 0;
    return -1;
}

uint8_t *__stdcall sprite_find_id(uint32_t id)
{
    if (!H(uint32_t, HSL_COUNT) || !HP(uint8_t *, HSL_HEAD))
        return NULL;
    for (uint8_t *p = SP(uint8_t *, HP(uint8_t *, HSL_HEAD), SP_NEXT); p != HP(uint8_t *, HSL_TAIL);
         p = SP(uint8_t *, p, SP_NEXT))
        if (S(uint32_t, p, SP_ID) == id)
            return p;
    return NULL;
}

/* The sprite before s (in level order) that is in the animation list */
uint8_t *__stdcall sprite_anim_prev(uint8_t *s)
{
    uint8_t *head = HP(uint8_t *, HSL_HEAD), *p;
    if (SP(uint8_t *, head, SP_ANEXT) == HP(uint8_t *, HSL_TAIL))
        return head;
    for (p = SP(uint8_t *, s, SP_PREV); p != head && !SP(uint8_t *, p, SP_APREV); p = SP(uint8_t *, p, SP_PREV))
        ;
    return p;
}

uint8_t *__cdecl sprite_alloc(void)
{
    uint8_t *s;
    if (H(uint32_t, HSL_COUNT) >= MAX_SPRITES)
        return NULL;
    s = plat_heap_alloc(SP_SIZE, 1);
    if (!s)
        return NULL;
    SP_SET(void *, s, SP_INFO, winmalloc(INFO_SIZE, 0));
    if (!SP(void *, s, SP_INFO)) {
        plat_heap_free(s);
        return NULL;
    }
    memset(SP(void *, s, SP_INFO), 0, INFO_SIZE);
    return s;
}

/* A new sprite, linked in by level (after the others of the same level) */
uint8_t *__stdcall sprite_new(int32_t level)
{
    uint8_t *s = sprite_alloc(), *at, *ap;
    if (!s)
        return NULL;
    S(int32_t, s, SP_LEVEL) = level;
    if (!H(uint32_t, HSL_COUNT) && !HP(void *, HSL_HEAD) && !HP(void *, HSL_TAIL)) {
        uint8_t *head = sprite_alloc(), *tail = sprite_alloc();
        if (!head || !tail)
            return NULL; /* original: leaks s */
        SP_SET(uint8_t *, s, SP_APREV, head);
        SP_SET(uint8_t *, s, SP_PREV, head);
        HP_SET(uint8_t *, HSL_HEAD, head);
        SP_SET(uint8_t *, s, SP_ANEXT, tail);
        SP_SET(uint8_t *, s, SP_NEXT, tail);
        HP_SET(uint8_t *, HSL_TAIL, tail);
        S(int32_t, head, SP_LEVEL) = -90000;
        S(int32_t, tail, SP_LEVEL) = 90000;
        SP_SET(uint8_t *, tail, SP_APREV, s);
        SP_SET(uint8_t *, head, SP_ANEXT, s);
        SP_SET(uint8_t *, tail, SP_PREV, s);
        SP_SET(uint8_t *, head, SP_NEXT, s);
        SP_SET(uint8_t *, tail, SP_ANEXT, NULL);
        SP_SET(uint8_t *, head, SP_APREV, NULL);
        SP_SET(uint8_t *, tail, SP_NEXT, NULL);
        SP_SET(uint8_t *, head, SP_PREV, NULL);
    } else {
        at = SP(uint8_t *, HP(uint8_t *, HSL_TAIL), SP_PREV);
        if (HP(void *, HSL_TOPMOST))
            at = SP(uint8_t *, at, SP_PREV);
        while (at && level < S(int32_t, at, SP_LEVEL))
            at = SP(uint8_t *, at, SP_PREV);
        /* original: no sprite can sort before the head (level -90000) */
        SP_SET(uint8_t *, s, SP_NEXT, SP(uint8_t *, at, SP_NEXT));
        SP_SET(uint8_t *, s, SP_PREV, at);
        SP_SET(uint8_t *, SP(uint8_t *, at, SP_NEXT), SP_PREV, s);
        SP_SET(uint8_t *, at, SP_NEXT, s);
        ap = sprite_anim_prev(s);
        SP_SET(uint8_t *, s, SP_ANEXT, SP(uint8_t *, ap, SP_ANEXT));
        SP_SET(uint8_t *, s, SP_APREV, ap);
        SP_SET(uint8_t *, SP(uint8_t *, ap, SP_ANEXT), SP_APREV, s);
        SP_SET(uint8_t *, ap, SP_ANEXT, s);
    }
    H(uint32_t, HSL_COUNT)++;
    return s;
}

/* Frees the cels that are allocated bitmaps (not resource ids), each once */
void __stdcall sprite_free_cels(uint8_t *s)
{
    uint32_t *cels = SP(uint32_t *, s, SP_CELS);
    for (uint32_t i = 0; i < S(uint32_t, s, SP_NCELS); i++) {
        int first = 1;
        for (uint32_t j = 0; first && j < i; j++)
            first = cels[j] != cels[i];
        if (first && cels[i] >> 16)
            winfree((void *)(uintptr_t)cels[i]);
    }
}

void __stdcall sprite_free(uint8_t *s)
{
    if (HP(uint8_t *, HSL_HEAD) == s)
        HP_SET(uint8_t *, HSL_HEAD, NULL);
    else if (HP(uint8_t *, HSL_TAIL) == s)
        HP_SET(uint8_t *, HSL_TAIL, NULL);
    if (HP(uint8_t *, HSL_TOPMOST) == s)
        HP_SET(uint8_t *, HSL_TOPMOST, NULL);
    if (SP(void *, s, SP_PARTS))
        plat_heap_free(SP(void *, s, SP_PARTS));
    if (SP(void *, s, SP_QUEUE))
        winfree(SP(void *, s, SP_QUEUE));
    if (SP(void *, s, SP_CELS))
        plat_heap_free(SP(void *, s, SP_CELS));
    if (SP(void *, s, SP_1C))
        plat_heap_free(SP(void *, s, SP_1C));
    if (SP(void *, s, SP_INFO))
        winfree(SP(void *, s, SP_INFO));
    plat_heap_free(s);
}

HLOCAL __stdcall local_copy(HLOCAL h)
{
    HLOCAL c;
    SIZE_T n;
    if (!h)
        return NULL;
    n = plat_heap_size(h);
    c = plat_heap_alloc(n, 1);
    if (c)
        memcpy(c, h, n);
    return c;
}

/* ---- creating and destroying ---- */

/* The bounds from cel 0: centered on the position, moved by the cel's offset */
int __stdcall sprite_bounds_from_first_cel(uint8_t *s)
{
    uint8_t *bmp = SPA(uint8_t *, s, SP_CELS, 0);
    SP_SET(uint8_t *, s, SP_BITMAP, bmp);
    S(int32_t, s, SP_RECT) = S(int32_t, s, SP_X) - (S(int32_t, bmp, 4) - 1) / 2 + S(int32_t, bmp, 0x14);
    S(int32_t, s, SP_RECT + 8) = S(int32_t, s, SP_RECT) + S(int32_t, bmp, 4);
    S(int32_t, s, SP_RECT + 4) = S(int32_t, s, SP_Y) - (S(int32_t, bmp, 0xc) - 1) / 2 + S(int32_t, bmp, 0x18);
    S(int32_t, s, SP_RECT + 12) = S(int32_t, s, SP_RECT + 4) + S(int32_t, bmp, 0xc);
    if (S(uint32_t, s, SP_SCROLLS))
        rc_offset((RECT *)(s + SP_RECT), H(int32_t, HSL_SCROLL_X), H(int32_t, HSL_SCROLL_Y));
    return 1;
}

uint8_t *__stdcall SpriteCreate(uint8_t *hsl, int32_t level, uint32_t bitmap)
{
    uint8_t *s;
    g_hsl_SET(hsl);
    s = sprite_new(level);
    if (!s) {
        DebugStr("SpriteCreate: out of memory");
        return NULL;
    }
    S(uint32_t, s, SP_POSITIONED) = 1;
    S(uint32_t, s, SP_MERGE) = H(uint32_t, HSL_DEFAULT_MERGE);
    if (bitmap) {
        uint32_t *cels = plat_heap_alloc(4, 1);
        if (!cels) {
            DebugStr("SpriteCreate: out of memory");
            return (uint8_t *)(uintptr_t)SpriteDestroy(hsl, s, 0, 0);
        }
        SP_SET(uint32_t *, s, SP_CELS, cels);
        S(uint32_t, s, SP_FORWARD) = 1;
        S(uint32_t, s, SP_NCELS) = 1;
        cels[0] = bitmap;
        if (!sprite_bounds_from_first_cel(s))
            return (uint8_t *)(uintptr_t)SpriteDestroy(hsl, s, 0, 0);
    }
    return s;
}

/* hide: hide it first if shown; free_bitmaps: free its allocated cels */
int __stdcall SpriteDestroy(uint8_t *hsl, uint8_t *s, int hide, int free_bitmaps)
{
    g_hsl_SET(hsl);
    if (sprite_check(s) < 0) {
        plat_debug_print("trying to delete an invalid sprite\n");
        return 0;
    }
    if (S(uint32_t, s, SP_VISIBLE) && hide)
        SpriteHide(hsl, s, 1);
    if (free_bitmaps)
        sprite_free_cels(s);
    if (HP(uint8_t *, HSL_CURRENT) == s) {
        HP_SET(uint8_t *, HSL_CURRENT, SP(uint8_t *, s, SP_APREV));
        if (!HP(uint8_t *, HSL_CURRENT))
            HP_SET(uint8_t *, HSL_CURRENT, NULL);
    }
    SP_SET(uint8_t *, SP(uint8_t *, s, SP_NEXT), SP_PREV, SP(uint8_t *, s, SP_PREV));
    SP_SET(uint8_t *, SP(uint8_t *, s, SP_PREV), SP_NEXT, SP(uint8_t *, s, SP_NEXT));
    /* original: a debug assertion when the sprite was the last one */
    if (SP(uint8_t *, s, SP_ANEXT))
        SP_SET(uint8_t *, SP(uint8_t *, s, SP_ANEXT), SP_APREV, SP(uint8_t *, s, SP_APREV));
    if (SP(uint8_t *, s, SP_APREV))
        SP_SET(uint8_t *, SP(uint8_t *, s, SP_APREV), SP_ANEXT, SP(uint8_t *, s, SP_ANEXT));
    SP_SET(uint8_t *, s, SP_ANEXT, SP_SET(uint8_t *, s, SP_APREV, NULL));
    SP_SET(uint8_t *, s, SP_NEXT, SP_SET(uint8_t *, s, SP_PREV, NULL));
    sprite_free(s);
    H(uint32_t, HSL_COUNT)--;
    return 0;
}

void __stdcall SpriteDestroyAll(uint8_t *hsl, int hide)
{
    uint8_t *s;
    g_hsl_SET(hsl);
    for (s = HP(uint8_t *, HSL_HEAD); s;) {
        uint8_t *next;
        if (hide && S(uint32_t, s, SP_VISIBLE))
            SpriteHide(hsl, s, 1);
        next = SP(uint8_t *, s, SP_NEXT);
        sprite_free(s);
        s = next;
    }
    HP_SET(void *, HSL_CURRENT, NULL);
    HP_SET(void *, HSL_TAIL, NULL);
    HP_SET(void *, HSL_HEAD, NULL);
    H(uint32_t, HSL_COUNT) = 0;
    H(uint32_t, HSL_ANIMATED) = 0;
}

/* original: copies the whole block, list links and the info block pointer included */
uint8_t *__stdcall SpriteCopy(uint8_t *hsl, uint8_t *src)
{
    uint8_t *s;
    HLOCAL cels;
    g_hsl_SET(hsl);
    s = sprite_new(S(int32_t, src, SP_LEVEL));
    if (!s)
        return NULL;
    cels = local_copy(SP(HLOCAL, src, SP_CELS));
    if (!cels)
        return (uint8_t *)(uintptr_t)SpriteDestroy(hsl, s, 0, 0);
    memcpy(s, src, SP_SIZE);
    SP_SET(HLOCAL, s, SP_CELS, cels);
    SP_SET(void *, s, SP_QUEUE_CUR, SP_SET(void *, s, SP_QUEUE, SP_SET(void *, s, SP_QUEUE_END, NULL)));
    if (SP(uint8_t *, src, SP_QUEUE) &&
        !SpriteSetQueue(hsl, s, SP(uint8_t *, src, SP_QUEUE),
                        (uint32_t)(SP(uint8_t *, src, SP_QUEUE_END) - SP(uint8_t *, src, SP_QUEUE))))
        return (uint8_t *)(uintptr_t)SpriteDestroy(hsl, s, 0, 0);
    S(uint32_t, s, SP_VISIBLE) = 0;
    S(uint32_t, s, SP_SCROLLS) = S(uint32_t, src, SP_SCROLLS);
    S(uint32_t, s, SP_MERGE) = H(uint32_t, HSL_DEFAULT_MERGE);
    return s;
}

/* ---- cels ---- */

static void cels_added(uint8_t *s, uint32_t n)
{
    if (S(uint32_t, s, SP_FORWARD) && S(uint32_t, s, SP_NCELS) - 1 == S(uint32_t, s, SP_LAST))
        S(uint32_t, s, SP_LAST) += n;
    else if (!S(uint32_t, s, SP_FORWARD) && S(uint32_t, s, SP_NCELS) - 1 == S(uint32_t, s, SP_FIRST))
        S(uint32_t, s, SP_FIRST) += n;
}

int __stdcall SpriteAppendBitmap(uint8_t *hsl, uint8_t *s, uint32_t bitmap)
{
    uint32_t *cels;
    g_hsl_SET(hsl);
    cels = SP(void *, s, SP_CELS)
               ? plat_heap_realloc(SP(HLOCAL, s, SP_CELS), S(uint32_t, s, SP_NCELS) * 4 + 4, 1)
               : plat_heap_alloc(4, 1);
    if (!cels) {
        DebugStr("SpriteAppendBitmap: out of memory");
        return 0;
    }
    cels[S(uint32_t, s, SP_NCELS)] = bitmap;
    SP_SET(uint32_t *, s, SP_CELS, cels);
    S(uint32_t, s, SP_BITMAP) = cels[0];
    if (!S(uint32_t, s, SP_NCELS)) {
        if (!sprite_bounds_from_first_cel(s))
            return 0;
        S(uint32_t, s, SP_LAST) = 1; /* original: 1, not 0, for the first cel */
        S(uint32_t, s, SP_FORWARD) = 1;
    } else {
        cels_added(s, 1);
    }
    S(uint32_t, s, SP_LOOPS) = S(uint32_t, s, SP_FIRST) != S(uint32_t, s, SP_LAST);
    S(uint32_t, s, SP_NCELS)++;
    return 1;
}

int __stdcall SpriteAppendBitmaps(uint8_t *hsl, uint8_t *s, const uint32_t *bitmaps, uint32_t n)
{
    uint32_t *cels;
    g_hsl_SET(hsl);
    cels = SP(void *, s, SP_CELS)
               ? plat_heap_realloc(SP(HLOCAL, s, SP_CELS), (S(uint32_t, s, SP_NCELS) + n) * 4, 1)
               : plat_heap_alloc(n << 2, 1);
    if (!cels) {
        DebugStr("SpriteAppendBitmaps: out of memory");
        return 0;
    }
    SP_SET(uint32_t *, s, SP_CELS, cels);
    S(uint32_t, s, SP_BITMAP) = cels[0];
    for (uint32_t i = 0; i < n; i++)
        cels[S(uint32_t, s, SP_NCELS) + i] = bitmaps[i];
    if (!S(uint32_t, s, SP_NCELS)) {
        if (!sprite_bounds_from_first_cel(s))
            return 0;
        S(uint32_t, s, SP_LAST) = n - 1;
        S(uint32_t, s, SP_FORWARD) = 1;
    } else {
        cels_added(s, n);
    }
    S(uint32_t, s, SP_NCELS) += n;
    S(uint32_t, s, SP_LOOPS) = S(uint32_t, s, SP_FIRST) != S(uint32_t, s, SP_LAST);
    return 1;
}

/* Sets the cel range first..last (backwards if last < first) and the current cel;
 * returns the number of cels in the range */
int __stdcall sprite_set_cels(uint8_t *s, uint32_t cel, uint32_t first, uint32_t last)
{
    if (first >= S(uint32_t, s, SP_NCELS) || last >= S(uint32_t, s, SP_NCELS))
        return 0;
    S(uint32_t, s, SP_FIRST) = first;
    S(uint32_t, s, SP_LAST) = last;
    S(uint32_t, s, SP_LOOPS) = last != first;
    S(uint32_t, s, SP_UPDATED) = 1;
    S(uint32_t, s, SP_FORWARD) = first <= last;
    if (!S(uint32_t, s, SP_FORWARD)) {
        S(uint32_t, s, SP_CEL) = (cel < last || first < cel) ? first : cel;
        return (int)(first - last + 1);
    }
    S(uint32_t, s, SP_CEL) = (cel < first || last < cel) ? first : cel;
    return (int)(last - first + 1);
}

/* New bounds from the current cel and the position, flips and scrolling */
void __stdcall sprite_update_bounds(uint8_t *s)
{
    uint8_t *bmp;
    RECT old;
    int w1, h1;
    if (!S(uint32_t, s, SP_POSITIONED))
        return;
    bmp = SP(uint8_t *, s, SP_BITMAP);
    w1 = S(int32_t, bmp, 4) - 1;
    h1 = S(int32_t, bmp, 0xc) - 1;
    memcpy(&old, s + SP_RECT, sizeof old);
    S(int32_t, s, SP_RECT) = S(int32_t, s, SP_X) - w1 / 2 +
                             (S(uint8_t, s, SP_FLIP_X) ? -S(int32_t, bmp, 0x14) : S(int32_t, bmp, 0x14));
    S(int32_t, s, SP_RECT + 8) = S(int32_t, s, SP_RECT) + S(int32_t, bmp, 4);
    S(int32_t, s, SP_RECT + 4) = S(int32_t, s, SP_Y) - h1 / 2 +
                                 (S(uint8_t, s, SP_FLIP_Y) ? -S(int32_t, bmp, 0x18) : S(int32_t, bmp, 0x18));
    S(int32_t, s, SP_RECT + 12) = S(int32_t, s, SP_RECT + 4) + S(int32_t, bmp, 0xc);
    if (S(uint32_t, s, SP_SCROLLS))
        rc_offset((RECT *)(s + SP_RECT), H(int32_t, HSL_SCROLL_X), H(int32_t, HSL_SCROLL_Y));
    if (SP(BoundsProc, SP(uint8_t *, s, SP_INFO), INFO_BOUNDS_PROC))
        SP(BoundsProc, SP(uint8_t *, s, SP_INFO), INFO_BOUNDS_PROC)(g_hsl, s, (RECT *)(s + SP_RECT));
    S(uint32_t, s, SP_MOVED) = intersect_rect(&old, &old, (RECT *)(s + SP_RECT));
}

/* Positioning on (1) or off (0): off keeps the position in the info block */
void __stdcall sprite_set_positioned(uint8_t *s, uint32_t on, int update)
{
    uint8_t *info = SP(uint8_t *, s, SP_INFO);
    if (S(uint32_t, s, SP_POSITIONED) == on)
        return;
    S(uint32_t, s, SP_POSITIONED) = on;
    if (!on) {
        S(int32_t, info, 0) = S(int32_t, s, SP_X);
        S(int32_t, info, 4) = S(int32_t, s, SP_Y);
        S(uint32_t, info, 0x40) = S(uint32_t, s, SP_FLIP_X);
    } else {
        S(int32_t, s, SP_X) = S(int32_t, info, 0);
        S(int32_t, s, SP_Y) = S(int32_t, info, 4);
        S(uint32_t, s, SP_FLIP_X) = S(uint32_t, info, 0x40);
        if (update) {
            if (!S(uint32_t, s, SP_NPARTS))
                sprite_update_bounds(s);
            else
                parts_update_bounds(s);
            sprite_reposition(s);
        }
    }
}

/* Shows the next cel of the range, wrapping around */
void __stdcall sprite_next_cel(uint8_t *s)
{
    if (S(uint32_t, s, SP_CALLBACK))
        sprite_callback(s);
    S(uint32_t, s, SP_NPARTS) = 0;
    S(uint32_t, s, SP_SHOWN_CEL) = S(uint32_t, s, SP_CEL);
    if (!S(uint32_t, s, SP_FORWARD)) {
        S(int32_t, s, SP_CEL)--;
        if (S(int32_t, s, SP_CEL) < S(int32_t, s, SP_LAST))
            S(uint32_t, s, SP_CEL) = S(uint32_t, s, SP_FIRST);
    } else {
        S(uint32_t, s, SP_CEL)++;
        if (S(uint32_t, s, SP_LAST) < S(uint32_t, s, SP_CEL))
            S(uint32_t, s, SP_CEL) = S(uint32_t, s, SP_FIRST);
    }
    S(uint32_t, s, SP_BITMAP) = SP(uint32_t *, s, SP_CELS)[S(uint32_t, s, SP_SHOWN_CEL)];
    sprite_update_bounds(s);
    S(uint32_t, s, SP_UPDATED) = 0;
}

/* A delay, or an index into the delay table */
int __cdecl sprite_delay(int value, char indexed)
{
    return indexed ? HP(int32_t *, HSL_DELAYS)[value] : value;
}

/* The queue's current wait command: starts the wait, then says when it is over */
int __stdcall sprite_wait_done(uint8_t *s)
{
    uint8_t *q = SP(uint8_t *, s, SP_QUEUE_CUR);
    DWORD now = plat_time_ms();
    if (!q[6]) {
        int32_t delay;
        q[6] = 1;
        if (!S(uint32_t, s, 0xd4) || !S(uint32_t, s, SP_NEXT_MOVE))
            S(uint32_t, s, SP_NEXT_MOVE) = now;
        memcpy(&delay, q + 2, 4);
        S(uint32_t, s, SP_NEXT_MOVE) += (uint32_t)sprite_delay(delay, (char)q[7]);
        return 0;
    }
    return S(uint32_t, s, SP_NEXT_MOVE) <= now;
}

/* ---- animation ---- */

void __cdecl sprite_service(void)
{
    uint8_t *hsl = g_hsl;
    HP(SpriteServiceFn, HSL_SERVICE)(H(uint32_t, HSL_SERVICE_ARG));
    g_hsl_SET(hsl);
}

uint32_t __stdcall sprite_done(uint8_t *s)
{
    uint8_t *hsl = g_hsl;
    uint32_t r = 0;
    if (HP(DoneProc, HSL_DONE_PROC))
        r = HP(DoneProc, HSL_DONE_PROC)(s, H(uint32_t, HSL_DONE_ARG));
    g_hsl_SET(hsl);
    return r;
}

/* One animation step for every sprite, in list order. A sprite on the interface panel
 * marks its rectangle dirty before and after it moves. */
void __stdcall SpriteAnimate(uint8_t *hsl)
{
    int stop = 0, n = 0;
    g_hsl_SET(hsl);
    if (HP(void *, HSL_SERVICE))
        sprite_service();
    H(uint32_t, HSL_ANIMATING)++;
    if (!H(uint32_t, HSL_COUNT)) {
        H(uint32_t, HSL_ANIMATING)--;
        return;
    }
    while (HP(uint8_t *, HSL_CURRENT)) {
        uint8_t *s = HP(uint8_t *, HSL_CURRENT);
        n++;
        if (stop) {
            H(uint32_t, HSL_ANIMATING)--;
            return;
        }
        if (SP(void *, s, SP_QUEUE_CUR) && S(uint32_t, s, SP_ENABLED) && !S(uint32_t, s, SP_PAUSED)) {
            int panel = H(uint32_t, HSL_DIRECTDRAW) && !H(uint32_t, HSL_B5C) && H(uint32_t, HSL_IFACE_ON) &&
                        !S(uint32_t, s, SP_SCROLLS) && S(int32_t, s, SP_RECT + 12) > H(int32_t, HSL_VIEW_BOTTOM);
            uint32_t moved;
            if (panel)
                dirty_add_if_shown(s);
            moved = sprite_step(s);
            if (panel)
                dirty_add_if_shown(HP(uint8_t *, HSL_CURRENT));
            stop = (int)sprite_done(HP(uint8_t *, HSL_CURRENT));
            if (moved)
                cmd_start(HP(uint8_t *, HSL_CURRENT));
            if (HP(void *, HSL_SERVICE))
                sprite_service();
            if (!HP(uint8_t *, HSL_CURRENT))
                break;
        }
        HP_SET(uint8_t *, HSL_CURRENT, SP(uint8_t *, HP(uint8_t *, HSL_CURRENT), SP_ANEXT));
    }
    H(uint32_t, HSL_ANIMATED) = (uint32_t)n;
    HP_SET(uint8_t *, HSL_CURRENT, SP(uint8_t *, HP(uint8_t *, HSL_HEAD), SP_ANEXT));
    H(uint32_t, HSL_ANIMATING)--;
}

void __stdcall sprite_set_paused(uint8_t *s, uint8_t pause)
{
    DWORD now;
    if (pause == S(uint32_t, s, SP_PAUSED))
        return;
    now = plat_time_ms();
    if (!pause)
        S(uint32_t, s, SP_NEXT_MOVE) += now - S(uint32_t, SP(uint8_t *, s, SP_INFO), INFO_PAUSED_AT);
    else
        S(uint32_t, SP(uint8_t *, s, SP_INFO), INFO_PAUSED_AT) = now;
    S(uint32_t, s, SP_PAUSED) = pause;
}

/* s = NULL: all sprites */
void __stdcall SpritePause(uint8_t *hsl, uint8_t *s, int pause)
{
    g_hsl_SET(hsl);
    pause = pause != 0;
    if (s) {
        sprite_set_paused(s, (uint8_t)pause);
        return;
    }
    if (H(uint32_t, HSL_COUNT) && HP(void *, HSL_HEAD)) {
        uint8_t *tail = HP(uint8_t *, HSL_TAIL);
        for (uint8_t *p = SP(uint8_t *, HP(uint8_t *, HSL_HEAD), SP_NEXT); p != tail; p = SP(uint8_t *, p, SP_NEXT))
            sprite_set_paused(p, (uint8_t)pause);
    }
}

/* ---- position, speed ---- */

int __stdcall SpriteGetBounds(uint8_t *hsl, uint8_t *s, RECT *r)
{
    g_hsl_SET(hsl);
    if (!s)
        return 0;
    memcpy(r, s + SP_RECT, sizeof *r);
    if (S(uint32_t, s, SP_SCROLLS))
        rc_offset(r, -H(int32_t, HSL_SCROLL_X), -H(int32_t, HSL_SCROLL_Y));
    return 1;
}

int __stdcall SpriteGetPosition(uint8_t *s, int32_t *pos)
{
    if (s) {
        pos[0] = S(int32_t, s, SP_X);
        pos[1] = S(int32_t, s, SP_Y);
    }
    return s != NULL;
}

/* Moves the sprite and its current path command by (dx, dy) */
void __stdcall SpriteOffset(uint8_t *hsl, uint8_t *s, int dx, int dy)
{
    int16_t *q;
    g_hsl_SET(hsl);
    sprite_move(s, dx, dy, 1, 1);
    q = SP(int16_t *, s, SP_QUEUE_CUR);
    if (!q)
        return;
    if (q[0] == 5) { /* a line: both ends */
        S(int32_t, q, 0x24) += dx;
        S(int32_t, q, 0x28) += dy;
        S(int32_t, q, 0x2c) += dx;
        S(int32_t, q, 0x30) += dy;
    } else if (q[0] == 9) {
        S(int32_t, q, 0x1c) += dx;
        S(int32_t, q, 0x20) += dy;
    }
}

void __stdcall SpriteSetPosition(uint8_t *hsl, uint8_t *s, int x, int y, int redraw)
{
    g_hsl_SET(hsl);
    sprite_move(s, x, y, redraw, 1);
}

void __stdcall SpriteSetMotion(uint8_t *s, int32_t ms)
{
    DWORD now;
    S(int32_t, s, SP_MOTION) = ms;
    now = plat_time_ms();
    S(uint32_t, s, SP_NEXT_STEP) = S(uint32_t, s, SP_SPEED) + now;
    S(uint32_t, s, SP_NEXT_MOVE) = (uint32_t)ms + now;
}

void __stdcall SpriteSetSpeed(uint8_t *s, int32_t ms)
{
    DWORD now;
    S(int32_t, s, SP_SPEED) = ms;
    now = plat_time_ms();
    S(uint32_t, s, SP_NEXT_STEP) = now + (uint32_t)ms;
    S(uint32_t, s, SP_NEXT_MOVE) = S(uint32_t, s, SP_MOTION) + now;
}

void __stdcall SpriteSetServiceProc(uint8_t *hsl, SpriteServiceFn proc, uint32_t arg)
{
    g_hsl_SET(hsl);
    HP_SET(SpriteServiceFn, HSL_SERVICE, proc);
    H(uint32_t, HSL_SERVICE_ARG) = arg;
}

/* ---- small getters and setters ---- */

void __stdcall SpriteBreakLoops(uint8_t *s, uint32_t v) { S(uint32_t, s, SP_BREAK_LOOPS) = v; }
void __stdcall SpriteCallBack(uint8_t *s, int on) { S(uint32_t, s, SP_CALLBACK) = on != 0; }
void __stdcall SpriteClearUpdate(uint8_t *s) { S(uint32_t, s, SP_UPDATED) = 0; }
void __stdcall SpriteEnable(uint8_t *s, uint32_t on) { S(uint32_t, s, SP_ENABLED) = on; }
uint32_t __stdcall SpriteGetExtraId(uint8_t *s) { return S(uint32_t, SP(uint8_t *, s, SP_INFO), INFO_EXTRA_ID); }
uint32_t __stdcall SpriteGetId(uint8_t *s) { return S(uint32_t, s, SP_ID); }
int32_t __stdcall SpriteGetLevel(uint8_t *s) { return S(int32_t, s, SP_LEVEL); }
uint32_t __stdcall SpriteGetNumCels(uint8_t *s) { return S(uint32_t, s, SP_NCELS); }
uint32_t __stdcall SpriteGetUserData(uint8_t *s) { return S(uint32_t, SP(uint8_t *, s, SP_INFO), INFO_USER); }
uint32_t __stdcall SpriteIsScrollable(uint8_t *s) { return S(uint32_t, s, SP_SCROLLS); }
uint32_t __stdcall SpriteIsVisible(uint8_t *s) { return S(uint32_t, s, SP_VISIBLE); }
int __stdcall SpriteIsValid(uint8_t *s) { return sprite_check(s) >= 0; }

void *__stdcall SpriteGetDC(uint8_t *hsl)
{
    g_hsl_SET(hsl);
    return HP(void *, HSL_DC);
}

uint32_t __stdcall SpriteGetNumSprites(uint8_t *hsl)
{
    g_hsl_SET(hsl);
    return H(uint32_t, HSL_COUNT);
}

uint32_t __stdcall SpriteGetNumMsgSprites(uint8_t *hsl)
{
    g_hsl_SET(hsl);
    return H(uint32_t, HSL_ANIMATED);
}

uint32_t __stdcall SpriteGetSprite(uint8_t *hsl, uint32_t unused)
{
    (void)unused;
    g_hsl_SET(hsl);
    plat_debug_print("**** SpriteGetSprite UNIMPLEMENTED ****\r\n"); /* original */
    return 0;
}

int __stdcall SpriteGetCell(uint8_t *s, uint32_t i, uint32_t *out)
{
    int ok = i < S(uint32_t, s, SP_NCELS);
    if (ok)
        *out = SP(uint32_t *, s, SP_CELS)[i];
    return ok;
}

void __stdcall SpriteGetInfo(uint8_t *s, uint32_t *info)
{
    info[1] = S(uint32_t, s, SP_BITMAP);
    info[0xb] = info[1] != 0;
    if (S(uint32_t, s, SP_NPARTS)) {
        for (uint32_t i = 0; i < S(uint32_t, s, SP_NPARTS); i++)
            info[i + 1] = *(uint32_t *)(SP(uint8_t *, s, SP_PARTS) + i * 0x14);
        info[0xb] = S(uint32_t, s, SP_NPARTS);
    }
    info[9] = S(uint32_t, s, SP_ENABLED);
    info[10] = S(uint32_t, s, SP_VISIBLE);
    info[0xd] = S(uint32_t, s, SP_X);
    info[0xe] = S(uint32_t, s, SP_Y);
    memcpy(info + 0xf, s + SP_RECT, 16);
    info[0xc] = S(uint32_t, s, SP_ID);
    info[0] = S(uint32_t, s, SP_QUEUE_CUR);
    info[0x13] = S(uint32_t, s, SP_FIRST);
    info[0x14] = S(uint32_t, s, SP_LAST);
    info[0x15] = S(uint32_t, s, SP_CEL);
    info[0x16] = S(uint32_t, s, SP_FORWARD);
}

/* ---- drawing helpers (assembly in the original, called through the safe wrapper) ---- */

void __stdcall SpriteCopyRect(uint8_t *dst, uint8_t *src, int32_t *r)
{
    if (!r || !src || !dst)
        return;
    if (S(int32_t, src, 4) < r[2])
        r[2] = S(int32_t, src, 4);
    if (S(int32_t, src, 0xc) < r[3])
        r[3] = S(int32_t, src, 0xc);
    if (r[2] - r[0] > 0 && r[3] - r[1] > 0) {
        dib_copy(dst, src, r[2] - r[0], r[3] - r[1], r[0], r[1], r[0], r[1], 0);
    }
}

uint32_t __stdcall SpriteCurvePoint(uint32_t a, uint32_t n, uint32_t c, uint32_t d, uint32_t e,
                                    uint32_t f, uint32_t g, uint32_t h, uint32_t i)
{
    if (n) {
        curve_point_asm(a, n, c, d, e, f, g, h, (int32_t *)(uintptr_t)i);
    }
    return 0;
}

int __stdcall SpriteLinePoint(uint32_t a, uint32_t n, uint32_t c, uint32_t d, uint32_t e,
                              uint32_t f, uint32_t g)
{
    if (n) {
        line_point(a, n, c, d, e, f, (int32_t *)(uintptr_t)g);
    }
    return n != 0;
}

/* ---- picking ---- */

static int in_rect(const int32_t *r, int x, int y) { return r[0] <= x && x < r[2] && r[1] <= y && y < r[3]; }

/* hidden sprites can be picked with pick mode 1, never with 2 */
static int pickable(uint8_t *s)
{
    uint32_t mode = S(uint32_t, SP(uint8_t *, s, SP_INFO), INFO_PICK_MODE);
    return mode != 2 && (S(uint32_t, s, SP_VISIBLE) || mode == 1);
}

int __stdcall SpriteIsPicked(uint8_t *hsl, uint8_t *s, int x, int y)
{
    g_hsl_SET(hsl);
    if (!pickable(s) || !in_rect((int32_t *)(s + SP_RECT), x, y))
        return 0;
    if (S(uint32_t, s, SP_PICK_BOUNDS))
        return 1;
    if (!S(uint32_t, s, SP_NPARTS))
        return bitmap_pixel(S(uint32_t, s, SP_BITMAP), x - S(int32_t, s, SP_RECT),
                            y - S(int32_t, s, SP_RECT + 4), S(uint32_t, s, SP_FLIP_X)) > 3;
    int32_t *part = SP(int32_t *, s, SP_PARTS);
    for (uint16_t i = 0; i < S(uint32_t, s, SP_NPARTS); i++, part += 5) /* 16-bit counter: original */
        if (in_rect(part + 1, x, y) &&
            bitmap_pixel(part[0], x - part[1], y - part[2], S(uint32_t, s, SP_FLIP_X)) > 3)
            return 1;
    return 0;
}

/* The topmost sprite with a pixel at x, y (any pixel, unlike SpriteIsPicked) */
uint8_t *__stdcall SpritePicked(uint8_t *hsl, int x, int y)
{
    g_hsl_SET(hsl);
    uint8_t *head = HP(uint8_t *, HSL_HEAD);
    if (!in_rect(&H(int32_t, HSL_VIEW), x, y) || !H(uint32_t, HSL_COUNT) || !head)
        return NULL;
    for (uint8_t *s = SP(uint8_t *, HP(uint8_t *, HSL_TAIL), SP_PREV); s != head; s = SP(uint8_t *, s, SP_PREV)) {
        if (!pickable(s) || !in_rect((int32_t *)(s + SP_RECT), x, y))
            continue;
        if (S(uint32_t, s, SP_PICK_BOUNDS))
            return s;
        if (!S(uint32_t, s, SP_NPARTS)) {
            if (bitmap_pixel(S(uint32_t, s, SP_BITMAP), x - S(int32_t, s, SP_RECT),
                             y - S(int32_t, s, SP_RECT + 4), S(uint32_t, s, SP_FLIP_X)))
                return s;
            continue;
        }
        int32_t *part = SP(int32_t *, s, SP_PARTS);
        for (uint32_t i = 0; i < S(uint32_t, s, SP_NPARTS); i++, part += 5)
            if (in_rect(part + 1, x, y) &&
                bitmap_pixel(part[0], x - part[1], y - part[2], S(uint32_t, s, SP_FLIP_X)))
                return s;
    }
    return NULL;
}

/* The cel (bitmap) of s with a pixel at x, y; parts are searched from the top */
uint32_t __stdcall SpriteCelPicked(uint8_t *hsl, uint8_t *s, int x, int y)
{
    g_hsl_SET(hsl);
    if (!pickable(s) || !in_rect((int32_t *)(s + SP_RECT), x, y))
        return 0;
    if (!S(uint32_t, s, SP_NPARTS))
        return bitmap_pixel(S(uint32_t, s, SP_BITMAP), x - S(int32_t, s, SP_RECT),
                            y - S(int32_t, s, SP_RECT + 4), S(uint32_t, s, SP_FLIP_X))
                   ? S(uint32_t, s, SP_BITMAP)
                   : 0;
    uint16_t n = (uint16_t)S(uint32_t, s, SP_NPARTS); /* 16 bits: original */
    int32_t *part = SP(int32_t *, s, SP_PARTS) + n * 5;
    while (n--) {
        part -= 5;
        if (in_rect(part + 1, x, y) &&
            bitmap_pixel(part[0], x - part[1], y - part[2], S(uint32_t, s, SP_FLIP_X)))
            return part[0];
    }
    return 0;
}

/* ---- cels ---- */

int __stdcall SpriteReplaceCell(uint8_t *hsl, uint8_t *s, int x, int y, int redraw, uint32_t bitmap)
{
    int ok = 1;
    g_hsl_SET(hsl);
    S(uint32_t, s, SP_VISIBLE) = 0;
    sprite_move(s, x, y, redraw, 0);
    if (S(uint32_t, s, SP_BITMAP) != bitmap) {
        if (!S(uint32_t, s, SP_BITMAP))
            ok = SpriteAppendBitmap(hsl, s, bitmap);
        else
            SpriteReplaceBitmap(hsl, s, S(uint32_t, s, SP_BITMAP), bitmap);
    }
    S(uint32_t, s, SP_VISIBLE) = 1;
    sprite_reposition(s);
    return ok;
}

/* Copies cel `from` of src to cel `to` of dst, adding cels to dst as needed */
int __stdcall sprite_copy_cel(uint8_t *src, uint8_t *dst, uint32_t from, uint32_t to)
{
    if (from >= S(uint32_t, src, SP_NCELS))
        return 0;
    uint32_t cel = SP(uint32_t *, src, SP_CELS)[from];
    if (!cel)
        return 0;
    if (to >= S(uint32_t, dst, SP_NCELS))
        for (uint32_t i = S(uint32_t, dst, SP_NCELS); i <= to; i++) {
            if (!SpriteAppendBitmap(g_hsl, dst, cel))
                return 0;
            SP(uint32_t *, dst, SP_CELS)[i] = cel;
        }
    SP(uint32_t *, dst, SP_CELS)[to] = cel;
    return 1;
}

int __stdcall SpriteReplaceCellRange(uint8_t *hsl, uint8_t *src, uint8_t *dst, uint32_t from, uint32_t to,
                                     uint32_t n)
{
    g_hsl_SET(hsl);
    for (uint32_t i = 0; i < n; i++)
        if (!sprite_copy_cel(src, dst, from + i, to + i))
            return 0;
    return 1;
}

void __stdcall SpriteSetCell(uint8_t *hsl, uint8_t *s, uint32_t cel)
{
    g_hsl_SET(hsl);
    if (S(uint32_t, s, SP_VISIBLE) && S(uint32_t, s, SP_SHOWN_CEL) <= S(uint32_t, s, SP_NCELS))
        SpriteShow(hsl, s, cel, 1);
    if (S(uint32_t, s, SP_SHOWN_CEL) == cel)
        return;
    sprite_set_positioned(s, 1, 0);
    S(uint32_t, s, SP_CC) = 0;
    if (cel < S(uint32_t, s, SP_NCELS)) {
        S(uint32_t, s, SP_CEL) = cel;
        S(uint32_t, s, SP_UPDATED) = 1;
    } else if (!S(uint32_t, s, SP_BITMAP)) {
        S(uint32_t, s, SP_CEL) = S(uint32_t, s, SP_SHOWN_CEL);
        S(uint32_t, s, SP_UPDATED) = 1;
    }
    if (S(uint32_t, s, SP_UPDATED))
        sprite_next_cel(s);
}

/* ---- levels ---- */

void __stdcall SpriteSetLevel(uint8_t *hsl, uint8_t *s, int32_t level)
{
    g_hsl_SET(hsl);
    if (sprite_check(s) < 0)
        return;
    /* (debug assertions of the original left out) */
    uint8_t *prev = SP(uint8_t *, s, SP_PREV), *next = SP(uint8_t *, s, SP_NEXT);
    SP_SET(uint8_t *, next, SP_PREV, prev);
    SP_SET(uint8_t *, prev, SP_NEXT, next);
    if (SP(uint8_t *, s, SP_ANEXT)) {
        SP_SET(uint8_t *, SP(uint8_t *, s, SP_ANEXT), SP_APREV, SP(uint8_t *, s, SP_APREV));
        SP_SET(uint8_t *, SP(uint8_t *, s, SP_APREV), SP_ANEXT, SP(uint8_t *, s, SP_ANEXT));
    }
    if (level < S(int32_t, s, SP_LEVEL)) {
        /* insert after the first sprite (searching back) with a level <= level */
        uint8_t *after = next;
        while (after != HP(uint8_t *, HSL_HEAD) && level < S(int32_t, after, SP_LEVEL))
            after = SP(uint8_t *, after, SP_PREV);
        SP_SET(uint8_t *, s, SP_PREV, after);
        SP_SET(uint8_t *, s, SP_NEXT, SP(uint8_t *, after, SP_NEXT));
        SP_SET(uint8_t *, SP(uint8_t *, after, SP_NEXT), SP_PREV, s);
        SP_SET(uint8_t *, after, SP_NEXT, s);
    } else {
        /* insert before the first sprite (searching on) with a level >= level */
        uint8_t *before = prev;
        while (before != HP(uint8_t *, HSL_TAIL) && S(int32_t, before, SP_LEVEL) < level)
            before = SP(uint8_t *, before, SP_NEXT);
        SP_SET(uint8_t *, s, SP_NEXT, before);
        SP_SET(uint8_t *, s, SP_PREV, SP(uint8_t *, before, SP_PREV));
        SP_SET(uint8_t *, SP(uint8_t *, before, SP_PREV), SP_NEXT, s);
        SP_SET(uint8_t *, before, SP_PREV, s);
    }
    if (SP(uint8_t *, s, SP_ANEXT)) {
        uint8_t *p = sprite_anim_prev(s);
        SP_SET(uint8_t *, s, SP_ANEXT, SP(uint8_t *, p, SP_ANEXT));
        SP_SET(uint8_t *, s, SP_APREV, p);
        SP_SET(uint8_t *, SP(uint8_t *, p, SP_ANEXT), SP_APREV, s);
        SP_SET(uint8_t *, p, SP_ANEXT, s);
    }
    S(int32_t, s, SP_LEVEL) = level;
}

/* Not exported, but the script queue calls it */
void __stdcall sprite_set_level_relative(uint8_t *hsl, uint32_t a, uint32_t b, uint32_t c)
{
    (void)a, (void)b, (void)c;
    g_hsl_SET(hsl);
    plat_debug_print("**** SpriteSetLevelRelative UNIMPLEMENTED ****\r\n"); /* original */
}

void __stdcall SpriteSetTopMost(uint8_t *hsl, uint8_t *s)
{
    g_hsl_SET(hsl);
    if (!s)
        HP_SET(uint8_t *, HSL_TOPMOST, NULL);
    if (sprite_check(s) >= 0)
        plat_debug_print("*** SpriteSetTopMost UNIMPLEMENTED ***\r\n"); /* original */
}

uint32_t __stdcall SpriteSwapOrder(uint8_t *hsl, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    (void)a, (void)b, (void)c, (void)d;
    g_hsl_SET(hsl);
    plat_debug_print("*** SpriteSwapOrder UNIMPLEMENTED ***\r\n"); /* original */
    return 0;
}

/* Adds s to the animation list (on) or removes it */
void __cdecl SpriteSetProcessMsgs(uint8_t *hsl, uint8_t *s, int on)
{
    g_hsl_SET(hsl);
    if (S(int, s, SP_NO_MSGS) != on)
        return;
    if (!on) {
        if (HP(uint8_t *, HSL_CURRENT) == s)
            HP_SET(uint8_t *, HSL_CURRENT, SP(uint8_t *, s, SP_ANEXT)
                                            ? SP(uint8_t *, s, SP_ANEXT)
                                            : SP(uint8_t *, HP(uint8_t *, HSL_HEAD), SP_ANEXT));
        SP_SET(uint8_t *, SP(uint8_t *, s, SP_ANEXT), SP_APREV, SP(uint8_t *, s, SP_APREV));
        SP_SET(uint8_t *, SP(uint8_t *, s, SP_APREV), SP_ANEXT, SP(uint8_t *, s, SP_ANEXT));
        SP_SET(uint8_t *, s, SP_APREV, NULL);
        SP_SET(uint8_t *, s, SP_ANEXT, NULL);
    } else {
        uint8_t *p = sprite_anim_prev(s);
        SP_SET(uint8_t *, SP(uint8_t *, p, SP_ANEXT), SP_APREV, s);
        SP_SET(uint8_t *, s, SP_ANEXT, SP(uint8_t *, p, SP_ANEXT));
        SP_SET(uint8_t *, s, SP_APREV, p);
        SP_SET(uint8_t *, p, SP_ANEXT, s);
    }
    S(uint32_t, s, SP_NO_MSGS) = !on;
}

/* ---- setters ---- */

#define INFO(type, s, off) S(type, SP(uint8_t *, s, SP_INFO), off)

void __stdcall SpriteSetColorMap(uint8_t *hsl, uint8_t *s, uint32_t map)
{
    g_hsl_SET(hsl);
    INFO(uint32_t, s, INFO_COLOR_MAP) = map;
}

void __stdcall SpriteSetDebugProc(uint8_t *hsl, uint32_t proc, uint32_t arg)
{
    g_hsl_SET(hsl);
    H(uint32_t, HSL_DONE_PROC) = proc;
    H(uint32_t, HSL_DONE_ARG) = arg;
}

void __stdcall SpriteSetDisplayProc(uint8_t *s, uint32_t proc, uint32_t arg)
{
    INFO(uint32_t, s, INFO_DISPLAY_PROC) = proc;
    S(uint32_t, s, SP_DISPLAY_ARG) = arg;
}

void __stdcall SpriteSetBoundsProc(uint8_t *s, uint32_t proc) { INFO(uint32_t, s, INFO_BOUNDS_PROC) = proc; }
void __stdcall SpriteSetExternalDraw(uint8_t *s, uint32_t v) { S(uint32_t, s, SP_EXTERNAL_DRAW) = v; }

void __stdcall SpriteSetExtOffsets(uint8_t *hsl, uint8_t *s, uint32_t offsets)
{
    g_hsl_SET(hsl);
    INFO(uint32_t, s, INFO_EXT_OFFSETS) = offsets;
}

void __stdcall SpriteSetExtraId(uint8_t *s, uint32_t id) { INFO(uint32_t, s, INFO_EXTRA_ID) = id; }

void __cdecl SpriteSetFlip(uint8_t *hsl, uint8_t *s, uint32_t fx, uint32_t fy)
{
    g_hsl_SET(hsl);
    uint32_t old = S(uint32_t, s, SP_FLIP_X);
    /* an unpositioned sprite keeps it in its info block, still compared with the current flip */
    uint32_t *flip = S(uint32_t, s, SP_POSITIONED) ? &S(uint32_t, s, SP_FLIP_X) : &INFO(uint32_t, s, INFO_FLIP);
    *flip = fy << 8 | fx;
    if (*flip != old) {
        if (S(uint32_t, s, SP_NPARTS))
            parts_update_bounds(s);
        sprite_reposition(s);
    }
}

void __stdcall SpriteSetId(uint8_t *s, uint32_t id) { S(uint32_t, s, SP_ID) = id; }
void __stdcall SpriteSetMerge(uint8_t *s, uint32_t v) { S(uint32_t, s, SP_MERGE) = v; }

void __stdcall SpriteSetMergeDefault(uint8_t *hsl, uint32_t v)
{
    g_hsl_SET(hsl);
    H(uint32_t, HSL_DEFAULT_MERGE) = v;
}

uint32_t __stdcall SpriteSetPaintHook(uint8_t *hsl, uint32_t proc, uint32_t arg, uint32_t *old_arg)
{
    g_hsl_SET(hsl);
    uint32_t old = H(uint32_t, HSL_PAINT_HOOK);
    if (old_arg)
        *old_arg = H(uint32_t, HSL_PAINT_HOOK_ARG);
    H(uint32_t, HSL_PAINT_HOOK) = proc;
    H(uint32_t, HSL_PAINT_HOOK_ARG) = arg;
    return old;
}

void __stdcall SpriteSetPickMode(uint8_t *s, uint32_t bounds, uint32_t mode)
{
    S(uint32_t, s, SP_PICK_BOUNDS) = bounds;
    INFO(uint32_t, s, INFO_PICK_MODE) = mode;
}

void __cdecl SpriteSetRedraw(uint8_t *hsl, uint8_t *s, uint32_t on, int update)
{
    g_hsl_SET(hsl);
    sprite_set_positioned(s, on, update);
}

/* returns whether messages were being sent */
int __stdcall SpriteSetSendMsg(uint8_t *hsl, int on)
{
    g_hsl_SET(hsl);
    int was = H(uint32_t, HSL_NO_SEND_MSG) == 0;
    H(uint32_t, HSL_NO_SEND_MSG) = on == 0;
    return was;
}

void __stdcall SpriteSetSpriteClipBox(uint8_t *s, const int32_t *r)
{
    S(uint32_t, s, SP_CLIPPED) = r && r[0] < r[2] && r[1] < r[3];
    if (S(uint32_t, s, SP_CLIPPED))
        memcpy(&INFO(uint8_t, s, INFO_CLIP_BOX), r, 16);
    else
        memset(&INFO(uint8_t, s, INFO_CLIP_BOX), 0, 16);
}

void __stdcall SpriteSetVarTable(uint8_t *hsl, uint32_t table)
{
    g_hsl_SET(hsl);
    H(uint32_t, HSL_DELAYS) = table;
}

void __stdcall SpriteSetPriority(uint8_t *s, uint32_t priority)
{
    S(uint32_t, s, SP_PRIORITY) = priority;
    S(uint32_t, s, SP_NEXT_STEP) = 0;
    S(uint32_t, s, SP_NEXT_MOVE) = priority ? plat_time_ms() : 0;
}

void __stdcall SpriteSetSpotColor(uint8_t *hsl, uint8_t color)
{
    (void)hsl;
    G(uint8_t, 0x10089e1c) = color;
}

void __stdcall SpriteSetSync(uint8_t *hsl, uint32_t on)
{
    g_hsl_SET(hsl);
    if (!on && !H(uint32_t, HSL_SYNC))
        return;
    H(uint32_t, HSL_SYNC) = on;
    if (!on)
        draw_view_sprites(&H(uint8_t, HSL_VIEW), 0x80000000);
}

uint32_t __stdcall SpriteSetUserData(uint8_t *s, uint32_t v)
{
    uint32_t old = INFO(uint32_t, s, INFO_USER);
    INFO(uint32_t, s, INFO_USER) = v;
    return old;
}

uint32_t __stdcall SpriteGetComposeBuffer(uint8_t *hsl)
{
    g_hsl_SET(hsl);
    return H(uint32_t, HSL_COMPOSE);
}

void __stdcall SpriteSetGraphicsQuality(uint8_t *hsl, const uint32_t *a, const uint32_t *b, uint32_t unused1,
                                         uint32_t unused2)
{
    (void)unused1, (void)unused2;
    g_hsl_SET(hsl);
    H(uint32_t, HSL_QUALITY_B7C) = *a;
    H(uint32_t, HSL_QUALITY_B74) = *b;
}

/* The interface layer is on when there is one and off is 0 */
void __stdcall sprite_set_interface(uint8_t *hsl, int off)
{
    g_hsl_SET(hsl);
    H(uint32_t, HSL_IFACE_ON) = H(uint32_t, HSL_IFACE) && !off;
    /* (ours) at free sizes the briefing's art (the pause screen) covers only its part of the
     * screen; nothing else is kept up to date, so the rest is shown black */
    plat_set_art_only(off && free_origin_shift(H(int32_t, HSL_WIDTH), H(int32_t, HSL_HEIGHT)));
    if (H(uint32_t, HSL_DIRECTDRAW)) {
        SpritePaintDirectDrawSurfacesBlack(hsl, H(uint32_t, HSL_WIDTH), H(uint32_t, HSL_HEIGHT));
        sprites_clear_dirty_flag();
    }
}

/* Moves the bitmaps, parts and position of src to dst */
void __stdcall SpriteTransfer(uint8_t *src, uint8_t *dst)
{
    S(uint32_t, dst, SP_BITMAP) = S(uint32_t, src, SP_BITMAP);
    S(uint32_t, src, SP_BITMAP) = 0;
    S(uint32_t, dst, SP_NPARTS) = S(uint32_t, src, SP_NPARTS);
    S(uint32_t, src, SP_NPARTS) = 0;
    if (SP(HLOCAL, dst, SP_PARTS))
        plat_heap_free(SP(HLOCAL, dst, SP_PARTS));
    S(uint32_t, dst, SP_PARTS) = S(uint32_t, src, SP_PARTS);
    S(uint32_t, src, SP_PARTS) = 0;
    S(uint32_t, dst, SP_VISIBLE) = S(uint32_t, src, SP_VISIBLE);
    memcpy(dst + SP_RECT, src + SP_RECT, 16);
    S(uint32_t, dst, SP_X) = S(uint32_t, src, SP_X);
    S(uint32_t, dst, SP_Y) = S(uint32_t, src, SP_Y);
    S(uint32_t, dst, 0xe0) = S(uint32_t, src, 0xe0);
    memcpy(dst + SP_OLD_RECT, src + SP_OLD_RECT, 16);
    S(uint32_t, src, 0xe0) = 0;
    S(uint32_t, src, SP_VISIBLE) = 0;
    S(uint32_t, src, SP_UPDATED) = 0;
    S(uint32_t, dst, SP_UPDATED) = 0;
}

/* Shakes the window contents by dx, dy and back, then repaints the uncovered edges */
void __stdcall SpriteScreenShake(uint8_t *hsl, int dx, int dy)
{
    RECT r, band;
    g_hsl_SET(hsl);
    plat_window_client_rect(HP(PlatWindow, HSL_HWND), (PlatRect *)&r);
    int32_t *view = &H(int32_t, HSL_VIEW);
    int mx = r.right - (view[2] - view[0] + 1), my = r.bottom - (view[3] - view[1] + 1);
    r.left = view[0], r.top = view[1], r.right = view[2], r.bottom = view[3];
    if (mx < 0 || my < 0)
        rc_inflate(&r, mx / 2, my / 2);
    plat_window_scroll(HP(PlatWindow, HSL_HWND), dx, dy, (PlatRect *)&r);
    plat_window_scroll(HP(PlatWindow, HSL_HWND), dx * -2, dy * -2, (PlatRect *)&r);
    plat_window_scroll(HP(PlatWindow, HSL_HWND), dx, dy, (PlatRect *)&r);
    plat_window_validate(HP(PlatWindow, HSL_HWND));
    if (dx < 0)
        dx = -dx;
    if (dy < 0)
        dy = -dy;
    if (dx) {
        band.left = r.left, band.top = r.top, band.bottom = r.bottom;
        band.right = r.left + dx + 1;
        SpritePaintRect(hsl, &band, 0);
        band.right = r.right;
        band.left = r.right - dx;
        SpritePaintRect(hsl, &band, 0);
    }
    if (dy) {
        band.left = r.left, band.top = r.top, band.right = r.right;
        band.bottom = r.top + dy;
        SpritePaintRect(hsl, &band, 0);
        band.bottom = r.bottom;
        band.top = r.bottom - dy - 1;
        SpritePaintRect(hsl, &band, 0);
    }
}

/* ---- scrolling ---- */

/* Clamps the scroll position pos so that the scroll clip box stays inside the scroll margins;
 * r gets the box used */
uint32_t __stdcall sprite_scroll_box(int32_t *r, int32_t *pos)
{
    if (!H(uint32_t, HSL_SCROLLABLE)) {
        memcpy(r, &H(int32_t, HSL_VIEW), 16);
        return pos[1] | pos[0];
    }
    memcpy(r, &H(int32_t, HSL_SCROLL_CLIP), 16);
    const int32_t *m = HP(uint8_t *, HSL_SCROLL_MARGINS_ALT) ? (int32_t *)(HP(uint8_t *, HSL_SCROLL_MARGINS_ALT) + 0x5c)
                                                             : &H(int32_t, HSL_SCROLL_MARGINS);
    int32_t ml = m[0], mt = m[1], mr = m[2], mb = m[3];
    /* (ours) a map no wider (or taller) than the view, as a small one can be at the free
     * sizes: both of the original's tests hold and each scroll threw it from one edge to
     * the other. It stays centred instead, at an odd x as scrolling keeps it */
    if (mr - ml <= r[2] - r[0] || mb - mt <= r[3] - r[1]) {
        int32_t cx = H(int32_t, HSL_SCROLL_X) + pos[0], cy = H(int32_t, HSL_SCROLL_Y) + pos[1];
        if (mr - ml <= r[2] - r[0]) {
            cx = (r[0] + r[2]) / 2 - (ml + mr) / 2;
            if (!(cx & 1))
                cx++;
        } else if (r[0] < cx + ml) {
            cx = r[0] - ml;
        } else if (cx + mr < r[2]) {
            cx = r[2] - mr;
        }
        if (mb - mt <= r[3] - r[1])
            cy = (r[1] + r[3]) / 2 - (mt + mb) / 2;
        else if (r[1] < cy + mt)
            cy = r[1] - mt;
        else if (cy + mb < r[3])
            cy = r[3] - mb;
        pos[0] = cx - H(int32_t, HSL_SCROLL_X);
        pos[1] = cy - H(int32_t, HSL_SCROLL_Y);
        return pos[1] | pos[0];
    }
    if (r[0] < H(int32_t, HSL_SCROLL_X) + pos[0] + ml)
        pos[0] = r[0] - ml - H(int32_t, HSL_SCROLL_X);
    else if (H(int32_t, HSL_SCROLL_X) + pos[0] + mr < r[2])
        pos[0] = r[2] - mr - H(int32_t, HSL_SCROLL_X);
    if (r[1] < H(int32_t, HSL_SCROLL_Y) + pos[1] + mt)
        pos[1] = r[1] - mt - H(int32_t, HSL_SCROLL_Y);
    else if (H(int32_t, HSL_SCROLL_Y) + pos[1] + mb < r[3])
        pos[1] = r[3] - mb - H(int32_t, HSL_SCROLL_Y);
    return pos[1] | pos[0];
}

void __stdcall SpriteCalculateScrollBox(uint8_t *hsl, int32_t *r, int32_t *pos)
{
    g_hsl_SET(hsl);
    sprite_scroll_box(r, pos);
}

void __stdcall SpriteGetAuxillaryScrollPos(uint8_t *hsl, int32_t *pos)
{
    g_hsl_SET(hsl);
    memcpy(pos, &H(int32_t, HSL_AUX_SCROLL), 8);
}

void __stdcall SpriteGetScrollBox(uint8_t *hsl, int32_t *r)
{
    g_hsl_SET(hsl);
    memcpy(r, &H(int32_t, HSL_SCROLL_BOX), 16);
}

void __stdcall SpriteGetScrollableClipBox(uint8_t *hsl, int32_t *r)
{
    g_hsl_SET(hsl);
    memcpy(r, &H(int32_t, HSL_SCROLL_CLIP), 16);
}

void __stdcall SpriteGetScrollPos(uint8_t *hsl, int32_t *pos)
{
    g_hsl_SET(hsl);
    pos[0] = H(int32_t, HSL_SCROLL_X);
    pos[1] = H(int32_t, HSL_SCROLL_Y);
}

void __stdcall SpriteOffsetAuxillaryScrollPos(uint8_t *hsl, int dx, int dy)
{
    g_hsl_SET(hsl);
    H(int32_t, HSL_AUX_SCROLL) += dx;
    H(int32_t, HSL_AUX_SCROLL + 4) += dy;
}

void __stdcall SpriteOffsetScrollPos(uint8_t *hsl, int dx, int dy)
{
    g_hsl_SET(hsl);
    H(int32_t, HSL_SCROLL_X) += dx;
    H(int32_t, HSL_SCROLL_Y) += dy;
}

void __stdcall SpriteSetAuxillaryScrollPos(uint8_t *hsl, const int32_t *pos)
{
    g_hsl_SET(hsl);
    memcpy(&H(int32_t, HSL_AUX_SCROLL), pos, 8);
}

/* Moves the bounds, parts and a pending move command of s by dx, dy */
void __stdcall sprite_offset_rects(uint8_t *s, int dx, int dy)
{
    rc_offset((RECT *)(s + SP_RECT), dx, dy);
    rc_offset((RECT *)(s + SP_OLD_RECT), dx, dy);
    for (uint32_t i = 0; i < S(uint32_t, s, SP_NPARTS); i++)
        rc_offset((RECT *)(SP(uint8_t *, s, SP_PARTS) + i * 0x14 + 4), dx, dy);
    int16_t *cmd = SP(int16_t *, s, SP_QUEUE_CUR);
    if (!cmd)
        return;
    int32_t *p = NULL;
    int n = 0;
    if (*cmd == 5) /* three points */
        p = (int32_t *)(cmd + 0xe), n = 3;
    else if (*cmd == 9) /* two points */
        p = (int32_t *)(cmd + 10), n = 2;
    for (int i = 0; i < n; i++)
        p[2 * i] += dx, p[2 * i + 1] += dy;
}

void __stdcall SpriteScrollOffset(uint8_t *hsl, uint8_t *s, int dx, int dy)
{
    g_hsl_SET(hsl);
    sprite_offset_rects(s, dx, dy);
    S(int32_t, s, SP_X) += dx;
    S(int32_t, s, SP_Y) += dy;
    INFO(int32_t, s, 0) = S(int32_t, s, SP_X);
    INFO(int32_t, s, 4) = S(int32_t, s, SP_Y);
}

/* Sets the position and recomputes the bounds from the current cel, without redrawing */
void __stdcall SpriteScrollPosition(uint8_t *hsl, uint8_t *s, int x, int y)
{
    g_hsl_SET(hsl);
    S(int32_t, s, SP_X) = x;
    S(int32_t, s, SP_Y) = y;
    INFO(int32_t, s, 0) = x;
    INFO(int32_t, s, 4) = y;
    uint8_t *bm = SP(uint8_t *, s, SP_BITMAP);
    if (!bm)
        bm = SPA(uint8_t *, s, SP_PARTS, 0); /* the first part (0 if none) */
    if (!bm)
        return;
    int32_t w = S(int32_t, bm, 4), h = S(int32_t, bm, 0xc);
    S(int32_t, s, SP_RECT) = x - (w - 1) / 2 + S(int32_t, bm, 0x14);
    S(int32_t, s, SP_RECT + 8) = S(int32_t, s, SP_RECT) + w;
    S(int32_t, s, SP_RECT + 4) = y - (h - 1) / 2 + S(int32_t, bm, 0x18);
    S(int32_t, s, SP_RECT + 12) = S(int32_t, s, SP_RECT + 4) + h;
    if (S(uint32_t, s, SP_SCROLLS))
        rc_offset((RECT *)(s + SP_RECT), H(int32_t, HSL_SCROLL_X), H(int32_t, HSL_SCROLL_Y));
}

/* 0x10062c34, 0x10062ccc, 0x10066a1c, 0x10062d30: the assembly routines, now in blit.c */
void __stdcall curve_point_asm(uint32_t step, uint32_t steps, int32_t x0, int32_t y0, int32_t cx, int32_t cy,
                               int32_t x1, int32_t y1, int32_t *out)
{
    G(uint32_t, 0x1007bd24) = curve_point(step, steps, x0, y0, cx, cy, x1, y1, out);
}

void __stdcall line_point_asm(uint32_t step, uint32_t steps, int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                              int32_t *out)
{
    line_point(step, steps, x0, y0, x1, y1, out);
}

uint32_t __stdcall bitmap_pixel_plain(uint32_t bm, int x, int y, uint32_t flip)
{
    return dib_pixel_plain((void *)(uintptr_t)bm, x, y, flip);
}

uint32_t __cdecl bitmap_pixel(uint32_t bm, int x, int y, uint32_t flip)
{
    return dib_pixel((void *)(uintptr_t)bm, x, y, flip);
}

/* ---- hit detection (0x10057f40-0x10058400; unused by Dominion) ----
 * Two sprites hit when their bitmaps (or any of their parts) both have a non-zero pixel
 * in the same place. The pixel test (blit.c) reads run-length bitmaps in the copy
 * routine's format, not the sprites' own, so it can't have worked on coded sprites. */

static uint32_t overlap_in(const int32_t *area, uint32_t bm1, const int32_t *r1, uint32_t bm2, const int32_t *r2,
                           const uint8_t *s1, const uint8_t *s2)
{
    return dib_overlap((void *)(uintptr_t)bm1, (void *)(uintptr_t)bm2, area[2] - area[0], area[3] - area[1],
                       area[0] - r1[0], area[1] - r1[1], area[0] - r2[0], area[1] - r2[1], S(uint32_t, s1, 0x7c),
                       S(uint32_t, s2, 0x7c));
}

/* 0x1005810d: any part of s1 against any part of s2 */
uint32_t __stdcall hit_parts_parts(uint8_t *s1, uint8_t *s2)
{
    int32_t area[4];
    int32_t *p1 = SP(int32_t *, s1, 0x20), *end1 = p1 + S(int32_t, s1, 0x90) * 5;
    for (; p1 < end1; p1 += 5) {
        int32_t *p2 = SP(int32_t *, s2, 0x20), *end2 = p2 + S(int32_t, s2, 0x90) * 5;
        for (; p2 < end2; p2 += 5)
            if (rect_intersect(area, p1 + 1, p2 + 1) && overlap_in(area, p1[0], p1 + 1, p2[0], p2 + 1, s1, s2))
                return 1;
    }
    return 0;
}

/* 0x1005821a: s1's bitmap against the parts of s2 */
uint32_t __stdcall hit_bitmap_parts(uint8_t *s1, uint8_t *s2)
{
    int32_t area[4];
    int32_t *p = SP(int32_t *, s2, 0x20), *end = p + S(int32_t, s2, 0x90) * 5;
    for (; p < end; p += 5)
        if (rect_intersect(area, (int32_t *)(s1 + 0x44), p + 1) &&
            overlap_in(area, S(uint32_t, s1, 0x18), (int32_t *)(s1 + 0x44), p[0], p + 1, s1, s2))
            return 1;
    return 0;
}

/* 0x10058090: at least one of the two has parts */
uint32_t __stdcall hit_parts(uint8_t *s1, uint8_t *s2)
{
    if (S(uint32_t, s1, 0x90) && S(uint32_t, s2, 0x90))
        return hit_parts_parts(s1, s2);
    return S(uint32_t, s1, 0x90) ? hit_bitmap_parts(s2, s1) : hit_bitmap_parts(s1, s2);
}

static uint32_t hit_in(const int32_t *area, uint8_t *s1, uint8_t *s2)
{
    if (S(uint32_t, s1, 0x90) || S(uint32_t, s2, 0x90))
        return hit_parts(s1, s2);
    if (!S(uint32_t, s1, 0x18) || !S(uint32_t, s2, 0x18))
        return 0;
    return overlap_in(area, S(uint32_t, s1, 0x18), (int32_t *)(s1 + 0x44), S(uint32_t, s2, 0x18),
                      (int32_t *)(s2 + 0x44), s1, s2);
}

/* hidden1, hidden2: test that sprite even when it is hidden. same_level: only when both
 * are on the same level. */
uint32_t __stdcall SpriteHitDetect(uint8_t *s1, uint8_t *s2, int hidden1, int hidden2, int same_level)
{
    int32_t area[4];
    if (same_level && S(int32_t, s2, 0x98) != S(int32_t, s1, 0x98))
        return 0;
    if ((!S(uint32_t, s1, 0xec) && !hidden1) || (!S(uint32_t, s2, 0xec) && !hidden2))
        return 0;
    if (!rect_intersect(area, (int32_t *)(s1 + 0x44), (int32_t *)(s2 + 0x44)))
        return 0;
    return hit_in(area, s1, s2);
}

/* The same within rectangle r in place of s1's bounds */
uint32_t __stdcall SpriteHitDetectRect(uint8_t *s1, uint8_t *s2, const int32_t *r)
{
    int32_t area[4];
    if (!S(uint32_t, s1, 0xec) || !S(uint32_t, s2, 0xec) || !rect_intersect(area, r, (int32_t *)(s2 + 0x44)))
        return 0;
    return hit_in(area, s1, s2);
}

/* 0x10064415 */
uint32_t __stdcall dib_overlap_asm(uint32_t a, uint32_t b, uint32_t w, uint32_t h, int ax, int ay, int bx, int by,
                                   uint32_t flipa, uint32_t flipb)
{
    return dib_overlap((void *)(uintptr_t)a, (void *)(uintptr_t)b, w, h, ax, ay, bx, by, flipa, flipb);
}
