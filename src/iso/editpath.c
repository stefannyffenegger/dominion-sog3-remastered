/* The game logic, 0x1009a882-0x1009c5c0: the map editor's path editing: key segments (0x46c
 * bytes each, in the path table +0xe113: +0 the count, +4 the room, +8 the entries; an
 * entry's +4..+0xa its two ends, +0x14/+0x16 its middle cell, +0x18 its links) drawn on the
 * map while editing (0x1017c9e8), the one being dragged in 0x1017c9ec. Not reached by a
 * test. */
#include "iso_core.h"
#include "aim.h"
#include "aislots.h"
#include "pathtable.h"
#include "rubber.h"
#include "editpath.h"
#include "crt.h"
#include "imports.h"
#include "platform.h"

#define TABLE IP(uint8_t *, 0xe113)
#define TABLE_SET(v_) IP_SET(uint8_t *, 0xe113, v_)
#define SEG(k) (PP(uint8_t *, TABLE, 8) + (k) * 0x46c)
#define EDITING G(int32_t, 0x1017c9e8)
#define PICKED G(int32_t, 0x1017c9ec)
#define orig_memcpy memcpy
#define SpriteGetScrollableClipBox_ ((void(__stdcall *)(void *, RECT *))imp_SpriteGetScrollableClipBox)
#define SpriteSetPaintHook_ ((uint32_t(__stdcall *)(void *, void *, uint8_t *, uint8_t *))imp_SpriteSetPaintHook)

/* 0x1009a882: a key segment added (the table grown by 10 when full: "ERROR: Memory
 * allocation" to the debug output on failure, 0); 1 */
int32_t __cdecl keyseg_add(int16_t x1, int16_t y1, int16_t x2, int16_t y2)
{
    if (!EDITING)
        return 0;
    int32_t *t = (int32_t *)TABLE;
    if (t[1] <= t[0]) {
        t[1] += 10;
        uint8_t *n = winmalloc((uint32_t)(t[1] * 0x46c), 0);
        if (!n) {
            plat_debug_print((const char *)ORIG_PTR(0x101532fc));
            return 0;
        }
        for (int32_t i = 0; i < t[0]; i++)
            orig_memcpy(n + i * 0x46c, (uint8_t *)(uintptr_t)t[2] + i * 0x46c, 0x46c);
        winfree((void *)(uintptr_t)t[2]);
        t[2] = (int32_t)(uintptr_t)n;
    }
    uint8_t *e = (uint8_t *)(uintptr_t)t[2] + t[0] * 0x46c;
    P(int16_t, e, 4) = x1;
    P(int16_t, e, 6) = y1;
    P(int16_t, e, 8) = x2;
    P(int16_t, e, 10) = y2;
    P(int32_t, e, 0) = 0;
    P(int16_t, e, 0x18) = 0;
    t[0]++;
    return 1;
}

/* 0x1009aa41: key segment `k` gets its ends and its middle cell (the cell of the ends'
 * midpoint, plus 32/16); whether editing */
int32_t __cdecl keyseg_set(int16_t k, int16_t x1, int16_t y1, int16_t x2, int16_t y2)
{
    if (!EDITING)
        return 0;
    uint8_t *e = SEG(k);
    P(int16_t, e, 4) = x1;
    P(int16_t, e, 6) = y1;
    P(int16_t, e, 8) = x2;
    P(int16_t, e, 10) = y2;
    P(int16_t, e, 0x14) = (int16_t)(((int32_t)x2 + x1) / 2);
    P(int16_t, e, 0x16) = (int16_t)(((int32_t)y1 + y2) / 2);
    P(int32_t, e, 0) = 0;
    P(int16_t, e, 0x18) = 0;
    int cx = P(int16_t, e, 0x14), cy = P(int16_t, e, 0x16), sx, sy;
    IsoVTilePos(g_iso, &cx, &cy, &sx, &sy);
    P(int16_t, e, 0x14) = (int16_t)(sx + 0x20);
    P(int16_t, e, 0x16) = (int16_t)(sy + 0x10);
    return 1;
}

/* 0x1009b04b: the distance of `p` from the line through `a` and `b`, the x87 way (the
 * length kept once unrounded, once as a float) */
long double __cdecl point_line_distance(const int32_t *a, const int32_t *b, const int32_t *p)
{
    long double len = crt_sqrt((double)((a[1] - b[1]) * (a[1] - b[1]) + (a[0] - b[0]) * (a[0] - b[0])));
    float flen = (float)len;
    long double t = (long double)((a[1] - p[1]) * (b[0] - a[0]) - (b[1] - a[1]) * (a[0] - p[0])) / (len * flen);
    float ft = (float)t;
    (void)ft;
    return aim_fabs((float)(t * flen));
}

/* 0x1009b8b4: whether a segment is being dragged */
int32_t __cdecl editpath_picked(void) { return PICKED > -1; }

/* 0x1009b2c0: a click starts a new segment at (x, y), the one dragged */
void __cdecl editpath_add(int16_t x, int16_t y)
{
    if (!EDITING)
        return;
    PICKED = *(int32_t *)TABLE;
    keyseg_add(x, y, x, y);
}

/* 0x1009b30c: the dragged segment's far end follows the mouse; the view redrawn */
void __cdecl editpath_drag(int16_t x, int16_t y)
{
    if (!EDITING)
        return;
    uint8_t *e = SEG(PICKED);
    keyseg_set((int16_t)PICKED, P(int16_t, e, 4), P(int16_t, e, 6), x, y);
    RECT r;
    SpriteGetScrollableClipBox_(IP(void *, ISO_HSL), &r);
    SpriteRefreshRect(IP(void *, ISO_HSL), &r);
}

/* 0x1009ad65: key segment `k` deleted (the later ones moved down; "Could not delete a key
 * segment" to the debug output for a bad one, 0); 1 */
int32_t __cdecl keyseg_delete(int32_t k)
{
    if (!EDITING)
        return 0;
    int32_t *t = (int32_t *)TABLE;
    if (k < 0 || t[0] <= k) {
        plat_debug_print((const char *)ORIG_PTR(0x10153340));
        return 0;
    }
    uint8_t *e = (uint8_t *)(uintptr_t)t[2];
    for (int32_t i = k; i < t[0] - 1; i++)
        memmove(e + i * 0x46c, e + (i + 1) * 0x46c, 0x46c);
    t[0]--;
    return 1;
}

/* 0x1009af2f: whether `p` is on the segment from `a` to `b`: inside its box (widened to
 * 10 when thinner) and within 0x101131e8 of its line */
int32_t __cdecl keyseg_hit(const int32_t *a, const int32_t *b, const int32_t *p)
{
    int32_t x0 = a[0] < b[0] ? a[0] : b[0], x1 = a[0] < b[0] ? b[0] : a[0];
    int32_t y0 = a[1] < b[1] ? a[1] : b[1], y1 = a[1] < b[1] ? b[1] : a[1];
    if (x1 - x0 < 10) {
        x0 -= 5;
        x1 += 5;
    }
    if (y1 - y0 < 10) {
        y0 -= 5;
        y1 += 5;
    }
    if (x0 <= p[0] && p[0] <= x1 && y0 <= p[1] && p[1] <= y1 &&
        point_line_distance(a, b, p) <= (long double)G(float, 0x101131e8))
        return 1;
    return 0;
}

/* 0x1009b0fd: the key segment under the point (its index, or -1; 0 when not editing) is
 * selected (+0 1; the others unselected unless `add`); the view redrawn */
int32_t __cdecl editpath_pick(const POINT *pt, int32_t add)
{
    if (!EDITING)
        return 0;
    int32_t hit = -1;
    uint8_t *e = PP(uint8_t *, TABLE, 8);
    int32_t n = *(int32_t *)TABLE;
    for (int32_t i = 0; i < n; i++) {
        int32_t a[2] = {P(int16_t, e, 4 + i * 0x46c), P(int16_t, e, 6 + i * 0x46c)};
        int32_t b[2] = {P(int16_t, e, 8 + i * 0x46c), P(int16_t, e, 10 + i * 0x46c)};
        if (keyseg_hit(a, b, (const int32_t *)pt) == 1) {
            hit = i;
            break;
        }
    }
    if (!add)
        for (int32_t i = 0; i < *(int32_t *)TABLE; i++)
            P(int32_t, e, i * 0x46c) = 0;
    if (hit > -1)
        P(int32_t, e, hit * 0x46c) = 1;
    RECT r;
    SpriteGetScrollableClipBox_(IP(void *, ISO_HSL), &r);
    SpriteRefreshRect(IP(void *, ISO_HSL), &r);
    return hit;
}

/* 0x1009b3cb: the dragged segment dropped at (x, y): kept when at least 0x101131ec long,
 * else deleted; no segment dragged any more */
void __cdecl editpath_drop(int16_t x, int16_t y)
{
    if (!EDITING)
        return;
    uint8_t *e = SEG(PICKED);
    int16_t x1 = P(int16_t, e, 4), y1 = P(int16_t, e, 6);
    long double len = crt_sqrt((double)((y1 - y) * (y1 - y) + (x1 - x) * (x1 - x)));
    if ((long double)G(float, 0x101131ec) <= len) {
        keyseg_set((int16_t)PICKED, x1, y1, x, y);
        RECT r;
        SpriteGetScrollableClipBox_(IP(void *, ISO_HSL), &r);
        SpriteRefreshRect(IP(void *, ISO_HSL), &r);
    } else {
        keyseg_delete(PICKED);
    }
    PICKED = -1;
}

/* One of the clip's moves: `base` + (c - (the x87 product d * slope, cut)), in 16 bits */
static int32_t clip_move(int32_t base, int32_t c, int32_t d, int32_t num, int32_t den)
{
    volatile float slope = (float)((long double)num / (long double)den);
    int16_t k = (int16_t)(int32_t)((long double)d * slope);
    return base + (int16_t)((int16_t)c - k);
}

/* 0x1009ba65: the segment from `a` to `b` clipped to `r` (left, top, right, bottom); 0 when
 * it is outside. The original's moves measure the y ones from the bottom and the x ones
 * from the left edge (the same results). */
int32_t __cdecl keyseg_clip(int32_t *a, int32_t *b, const int32_t *r)
{
    if (a[0] < b[0]) {
        if (b[0] < r[0] || r[2] < a[0])
            return 0;
        if (a[0] < r[0]) {
            a[1] = clip_move(r[3], a[1] - r[3], a[0] - r[0], b[1] - a[1], b[0] - a[0]);
            a[0] = r[0];
        }
        if (r[2] < b[0]) {
            b[1] = clip_move(r[3], a[1] - r[3], a[0] - r[2], b[1] - a[1], b[0] - a[0]);
            b[0] = r[2];
        }
    } else {
        if (a[0] < r[0] || r[2] < b[0])
            return 0;
        if (b[0] < r[0]) {
            b[1] = clip_move(r[3], b[1] - r[3], b[0] - r[0], a[1] - b[1], a[0] - b[0]);
            b[0] = r[0];
        }
        if (r[2] < a[0]) {
            a[1] = clip_move(r[3], b[1] - r[3], b[0] - r[2], a[1] - b[1], a[0] - b[0]);
            a[0] = r[2];
        }
    }
    if (a[1] < b[1]) {
        if (b[1] < r[1] || r[3] < a[1])
            return 0;
        if (a[1] < r[1]) {
            a[0] = clip_move(r[0], a[0] - r[0], a[1] - r[1], b[0] - a[0], b[1] - a[1]);
            a[1] = r[1];
        }
        if (r[3] < b[1]) {
            b[0] = clip_move(r[0], a[0] - r[0], a[1] - r[3], b[0] - a[0], b[1] - a[1]);
            b[1] = r[3];
        }
    } else {
        if (a[1] < r[1] || r[3] < b[1])
            return 0;
        if (b[1] < r[1]) {
            b[0] = clip_move(r[0], b[0] - r[0], b[1] - r[1], a[0] - b[0], a[1] - b[1]);
            b[1] = r[1];
        }
        if (r[3] < a[1]) {
            a[0] = clip_move(r[0], b[0] - r[0], b[1] - r[3], a[0] - b[0], a[1] - b[1]);
            a[1] = r[3];
        }
    }
    return 1;
}

/* 0x1009b8dd: a line from `a` to `b` in colour `c` into an 8-bit buffer (Bresenham) */
void __cdecl draw_line8(uint8_t *bits, int16_t pitch, const int32_t *a, const int32_t *b, uint8_t c)
{
    int32_t ax = b[0] - a[0] < 0 ? a[0] - b[0] : b[0] - a[0], ay = b[1] - a[1] < 0 ? a[1] - b[1] : b[1] - a[1];
    int32_t sx = b[0] - a[0] < 0 ? -1 : 1, sy = b[1] - a[1] < 0 ? -1 : 1;
    int32_t x = a[0], y = a[1], e;
    if (ay * 2 < ax * 2) {
        e = -(ax * 2 >> 1);
        for (;;) {
            e += ay * 2;
            bits[pitch * y + x] = c;
            if (b[0] == x)
                break;
            if (e > -1) {
                y += sy;
                e -= ax * 2;
            }
            x += sx;
        }
    } else {
        e = -(ay * 2 >> 1);
        for (;;) {
            e += ax * 2;
            bits[pitch * y + x] = c;
            if (b[1] == y)
                break;
            if (e > -1) {
                x += sx;
                e -= ay * 2;
            }
            y += sy;
        }
    }
}

/* 0x1009b4fc: while editing, the key segments drawn into the compose buffer (the view
 * centred in it when smaller), the selected ones in colour 0xca, the others 0x66 */
void __cdecl editpath_redraw(void)
{
    int32_t *t = (int32_t *)TABLE;
    if (!EDITPATH_GetEditModeC() || !t)
        return;
    void *hsl = IP(void *, ISO_HSL);
    int32_t pos[2];
    SpriteGetScrollPos(hsl, pos);
    RECT r;
    SpriteGetScrollableClipBox_(hsl, &r);
    r.left -= pos[0];
    r.right -= pos[0];
    r.top -= pos[1];
    r.bottom -= pos[1];
    uint8_t *buf = (uint8_t *)SpriteGetComposeBuffer(hsl);
    uint8_t *bits = PP(uint8_t *, buf, 0x20);
    int16_t pitch = (int16_t)P(int32_t, buf, 8), height = (int16_t)P(int32_t, buf, 0xc);
    int16_t w = (int16_t)((int16_t)r.right - (int16_t)r.left), h = (int16_t)((int16_t)r.bottom - (int16_t)r.top);
    if (h < height)
        bits += ((int16_t)(height - h) - 0x50) / 2 * (int32_t)pitch;
    if (w < pitch)
        bits += (int16_t)(pitch - w) / 2;
    for (int32_t i = 0; i < t[0]; i++) {
        uint8_t *e = (uint8_t *)(uintptr_t)t[2] + i * 0x46c;
        uint8_t c = P(int32_t, e, 0) == 1 ? 0xca : 0x66;
        int32_t a[2] = {P(int16_t, e, 4), P(int16_t, e, 6)}, b[2] = {P(int16_t, e, 8), P(int16_t, e, 10)};
        if (keyseg_clip(a, b, (const int32_t *)&r) == 1) {
            a[0] = (int16_t)((int16_t)a[0] - (int16_t)r.left);
            a[1] = (int16_t)((int16_t)a[1] - (int16_t)r.top);
            b[0] = (int16_t)((int16_t)b[0] - (int16_t)r.left);
            b[1] = (int16_t)((int16_t)b[1] - (int16_t)r.top);
            draw_line8(bits, pitch, a, b, c);
        }
    }
}

/* 0x1009ae32 (exported): every selected key segment deleted; the view redrawn */
int32_t __cdecl EDITPATH_DeleteAllSelectedKeySegmentsC(uint8_t *iso)
{
    g_iso_SET(iso);
    if (!EDITING)
        return 0;
    for (;;) {
        int32_t *t = (int32_t *)TABLE, k = -1;
        uint8_t *e = (uint8_t *)(uintptr_t)t[2];
        for (int32_t i = 0; i < t[0]; i++)
            if (P(int32_t, e, i * 0x46c) == 1) {
                k = i;
                break;
            }
        if (k < 0)
            break;
        keyseg_delete(k);
    }
    RECT r;
    SpriteGetScrollableClipBox_(IP(void *, ISO_HSL), &r);
    SpriteRefreshRect(IP(void *, ISO_HSL), &r);
    return 1;
}

/* 0x1009b766 (exported): path editing begins (not with sprites on): the path table made if
 * missing, the paint hook set (the old one kept in +0xd7db/+0xd7d7), the view redrawn */
void __cdecl EDITPATH_BeginEditModeC(uint8_t *iso)
{
    g_iso_SET(iso);
    if (I(int32_t, 0x154))
        return;
    if (!TABLE)
        path_table_init();
    PICKED = -1;
    EDITING = 1;
    I(uint32_t, 0xd7db) = SpriteSetPaintHook_(IP(void *, ISO_HSL), (void *)editpath_paint_hook, g_iso, g_iso + 0xd7d7);
    RECT r;
    SpriteGetScrollableClipBox_(IP(void *, ISO_HSL), &r);
    SpriteRefreshRect(IP(void *, ISO_HSL), &r);
}

/* 0x1009c050 (exported): while editing (no sprites), the key segments drawn on the radar
 * image (+0xbefe: +8 width, +0xc height, +0x20 bits), scaled from the map's tiles
 * (+0xd6f1/+0xd6f5; the aspect of +0x1a9c * 2 to +0x1a98, and the playable area's) and
 * centred: the segments (selected ones 0xca, the others 0x66), then the links between
 * their middle cells (0x66). The original also reads the scroll position, unused. */
void __cdecl EDITPATH_DrawKeyPointSegmentsOnRadarC(void)
{
    if (I(int32_t, 0x154) || !EDITPATH_GetEditModeC() || !TABLE)
        return;
    int32_t *t = (int32_t *)TABLE;
    int32_t x0 = 0x20 - I(int32_t, 0xd709), y0 = 0x10 - I(int32_t, 0xd71e);
    int32_t x1 = I(int32_t, 0xd709) - 0x20, y1 = I(int32_t, 0xd71e) - 0x10;
    volatile float w = (float)(x1 - x0), h = (float)(y1 - y0);
    uint8_t *radar = IP(uint8_t *, 0xbefe);
    int32_t rw = P(int32_t, radar, 8), rh = P(int32_t, radar, 0xc);
    uint8_t *bits = PP(uint8_t *, radar, 0x20);
    int32_t pos[2];
    SpriteGetScrollPos(IP(void *, ISO_HSL), pos);
    volatile float fx = 1.0f, fy = 1.0f;
    if (I(int32_t, 0x1a9c) * 2 < I(int32_t, 0x1a98))
        fx = (float)((long double)(I(int32_t, 0x1a9c) * 2) / (long double)I(int32_t, 0x1a98));
    else
        fy = 2.0f;
    volatile float sx = (float)((long double)rw / (long double)I(int32_t, 0xd6f1) * fx);
    volatile float sy = (float)((long double)rh / (long double)I(int32_t, 0xd6f5) * fy);
    if (h < w) {
        volatile float k = (float)((long double)h / w);
        sy = (float)((long double)k * sy);
    } else {
        volatile float k = (float)((long double)w / h);
        sx = (float)((long double)k * sx);
    }
    int32_t cx = rw / 2, cy = rh / 2;
#define SX(v) ((int32_t)((long double)(v) * sx) + cx)
#define SY(v) ((int32_t)((long double)(v) * sy) + cy)
    for (int32_t i = 0; i < t[0]; i++) {
        uint8_t *e = (uint8_t *)(uintptr_t)t[2] + i * 0x46c;
        uint8_t c = P(int32_t, e, 0) == 1 ? 0xca : 0x66;
        int32_t a[2] = {SX(P(int16_t, e, 4)), SY(P(int16_t, e, 6))};
        int32_t b[2] = {SX(P(int16_t, e, 8)), SY(P(int16_t, e, 10))};
        draw_line8(bits, (int16_t)rw, a, b, c);
    }
    for (int32_t i = 0; i < t[0]; i++) {
        uint8_t *e = (uint8_t *)(uintptr_t)t[2] + i * 0x46c;
        int32_t a[2] = {SX(P(int16_t, e, 0x14)), SY(P(int16_t, e, 0x16))};
        if (P(int16_t, e, 0x18) <= 0)
            continue;
        for (int j = 0; j < 0x14; j++) {
            int32_t n = P(int16_t, e, 0x1a + j * 4);
            if (n < 0 || n >= t[0])
                continue;
            uint8_t *q = (uint8_t *)(uintptr_t)t[2] + n * 0x46c;
            int32_t b[2] = {SX(P(int16_t, q, 0x14)), SY(P(int16_t, q, 0x16))};
            draw_line8(bits, (int16_t)rw, a, b, 0x66);
        }
    }
#undef SX
#undef SY
}
