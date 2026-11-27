/* The game logic, 0x1005b4ad-0x1005bee8: the exports for the build list's results text,
 * whether this player has an ally, and a progress bar's fill. */
#include <string.h>
#include "iso_core.h"
#include "buildresults.h"

#define g_strcpy ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c70)
#define g_strcat ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c80)

#define TABLE_ROW(off, row) (*I(int32_t **, off) + I(int32_t *, off)[0xb] * (row))
#define UNIT_NAME(side, type) ((const char *)ORIG_PTR(0x1013b548) + (side) * 0x267 + (type) * 0xf)

/* 0x1005b4ad: into script string variable `var`, the names of what building type `type`
 * leads to for player `player`: of the 0x28 build list entries (iso+0x18dc; -666 empty),
 * classes below 0x50 or above 0x87 and 100 and 0x60 (not 0x40; only the first wall), whose
 * type the player's side (iso+0x1baa) may have (iso+0x1968), and whose last prerequisite
 * (the entry before the -1 in iso+0x18e4, 1000 added when it is an alternative) is `type`.
 * First pass the required ones, "%s" then "-%s", second pass the alternatives, "(%s)" then
 * "-(%s)" (the separator only after a first required one). Returns 1 when one was written */
int __cdecl IsoGetUnitStringAndBuildResults(void *iso, int32_t type, uint32_t var, int32_t player)
{
    int written = 0;
    DebugStr((const char *)ORIG_PTR(0x1013f010), type, var, player); /* "IsoGetUnitStringAndBuildResults(%d,%d,%d)" */
    g_iso = iso;
    char *out = RtGetVariableString(I(void *, ISO_APP), var);
    g_strcpy(out, (const char *)ORIG_PTR(0x1013f03c));
    for (int pass = 0; pass < 2; pass++) {
        int wall = 0;
        uint32_t alternative = 0;
        for (int32_t e = 0; e < 0x28; e++) {
            if (TABLE_ROW(0x18dc, e)[0] == -666)
                continue;
            int32_t cls = TABLE_ROW(0x18dc, e)[2];
            if ((cls >= 0x50 && cls <= 0x87 && cls != 100 && cls != 0x60) || cls == 0x40)
                continue;
            if (cls >= 0x88 && cls <= 0x9f) {
                if (wall)
                    continue;
                wall = 1;
            }
            int32_t t = cls >> 2;
            int leads = 0;
            if (TABLE_ROW(0x1968, t)[I(uint8_t, player * ISO_PLAYER_SIZE + 0x1baa)]) {
                int32_t last = -1;
                for (int i = 0; i < 10; i++) {
                    alternative = 0;
                    int32_t r = TABLE_ROW(0x18e4, t)[i];
                    if (r == -1) {
                        alternative = last > 999;
                        if (alternative)
                            last -= 1000;
                        last >>= 2;
                        leads = last == type;
                        break;
                    }
                    last = r;
                }
            }
            if (!leads)
                continue;
            char s[0x80];
            wsprintfA(s, (const char *)ORIG_PTR(0x1013f040));
            const char *name = UNIT_NAME(I(uint8_t, player * ISO_PLAYER_SIZE + 0x1b9f), t);
            if (!written) {
                if (!alternative && pass == 0) {
                    wsprintfA(s, (const char *)ORIG_PTR(0x1013f04c), name); /* "%s" */
                    written = 1;
                } else if (alternative && pass == 1) {
                    wsprintfA(s, (const char *)ORIG_PTR(0x1013f044), name); /* "(%s)" */
                    written = 1;
                }
            } else if (!alternative && pass == 0) {
                wsprintfA(s, (const char *)ORIG_PTR(0x1013f058), name); /* "-%s" */
            } else if (alternative && pass == 1) {
                wsprintfA(s, (const char *)ORIG_PTR(0x1013f050), name); /* "-(%s)" */
            }
            g_strcat(out, s);
        }
    }
    return written;
}

/* 0x1005bdfe: 1 when this player has an ally other than itself */
int __cdecl IsoIsAllied(void *iso)
{
    g_iso = iso;
    DebugStr((const char *)ORIG_PTR(0x1013f4d0)); /* "IsoIsAllied()" */
    int32_t me = I(int32_t, 0x1b65);
    for (uint8_t p = 0; p < 8; p++) {
        if ((I(uint8_t, me * ISO_PLAYER_SIZE + 0x1ba0) & (1u << p)) && (uint32_t)p != (uint32_t)me) {
            DebugStr((const char *)ORIG_PTR(0x1013f4e0), me, p); /* "player %d is allied w/ player %d" */
            return 1;
        }
        DebugStr((const char *)ORIG_PTR(0x1013f504), me, p); /* "player %d is not allied w/ player %d" */
    }
    return 0;
}

/* 0x1005bee8: frame `frame` of picture resource `res` filled `part` / `whole` of its width
 * from the left with colour 0xdd, the rest 0 */
void __cdecl IsoFillProgressBar(void *iso, uint32_t res, int32_t frame, int32_t part, int32_t whole)
{
    g_iso = iso;
    uint8_t *pic = ((uint8_t **)RtGetResource(I(void *, ISO_APP), res))[1];
    if (!pic)
        return;
    uint8_t *f = P(uint8_t **, pic, 0x24)[frame];
    int32_t w = P(int32_t, f, 8), h = P(int32_t, f, 0xc);
    int32_t n = w * part / whole;
    if (n >= w)
        n = w;
    memset(P(uint8_t *, f, 0x20), 0, (size_t)(h * w));
    for (int32_t y = 0; y < h; y++)
        memset(P(uint8_t *, f, 0x20) + y * w, 0xdd, (size_t)n);
}
