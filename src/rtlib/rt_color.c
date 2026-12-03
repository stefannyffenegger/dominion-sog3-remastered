/* Engine core, 0x100185c9-0x10018715: palette entries for colors a script asks for.
 * The rest of 0x10017f60-0x10018ea0 (device bitmaps into sprite bitmaps, a file's icon
 * drawn into a sprite, printing a bitmap resource) was dropped in step 3b: Dominion uses
 * none of it (docs/HIDDEN_AND_UNUSED.md). Rewritten from the original. */
#include "rtcore.h"
#include "rt.h"
#include "rt_color.h"

#define RU(off) R(U, off)

#define RT_COLORS 0x3e3b      /* colors added after the 10 fixed ones */
#define RT_COLORS_KEPT 0x3df7 /* palette entries the added colors may not take */
#define FIRST_COLOR 10

static int iabs(int v) { return v < 0 ? -v : v; }

static uint8_t *pal(U i) { return g_rt + RT_PALETTE + i * 4; }

/* 0x100186a5: the palette entry already added for `rgb`, or -1 */
int __stdcall color_find(U rgb)
{
    U want = (rgb & 0xffffff) | 0x01000000;
    U *e = (U *)pal(FIRST_COLOR);
    for (U i = 0; i < RU(RT_COLORS); i++)
        if (e[i] == want)
            return (int)(i + FIRST_COLOR);
    return -1;
}

/* 0x10018655: adds `entry` to the palette */
int __stdcall color_add(U entry)
{
    U n = RU(RT_COLORS);
    ((U *)pal(FIRST_COLOR))[n] = entry;
    RU(RT_COLORS) = n + 1;
    return (int)(n + FIRST_COLOR);
}

/* 0x10018715: the added color nearest to `rgb` (sum of differences); 0xff if none */
U __stdcall color_nearest(U rgb)
{
    int best = 1000;
    U found = 0xff;
    for (U i = FIRST_COLOR; i < RU(RT_COLORS) + FIRST_COLOR; i++) {
        int d = iabs((int)pal(i)[2] - (int)(rgb >> 16 & 0xff)) + iabs((int)pal(i)[1] - (int)(rgb >> 8 & 0xff)) +
                iabs((int)pal(i)[0] - (int)(rgb & 0xff));
        if (d < best) {
            found = i;
            best = d;
        }
    }
    return found;
}

/* 0x100185c9: a palette index for `rgb`: the added one, a new one while there is room,
 * or the nearest */
U __stdcall color_index(U rgb)
{
    U entry = (rgb & 0xffffff) | 0x01000000;
    int i = color_find(entry);
    if (i < 0 && 0xecu - RU(RT_COLORS_KEPT) > RU(RT_COLORS))
        i = color_add(entry);
    if (i < 0)
        i = (int)color_nearest(entry);
    return (uint8_t)i;
}
