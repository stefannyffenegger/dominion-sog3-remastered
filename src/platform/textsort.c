/* Text as the user's locale sorts it, Windows' lstrcmpA and lstrcmpiA (CompareStringA in
 * US English, Windows-1252), and CharLowerA on one character: for the POSIX implementation,
 * and compared with Windows' under Wine by tests/platform/strcheck.c. The scripts' string
 * comparison returns this result.
 *
 * Windows compares in levels, each over the whole text: first the primary weights (the
 * letters as such: "a" and "A" and "ä" alike, "æ" as two), then the diacritics, then the
 * case, and last the characters it otherwise ignores (an apostrophe, a hyphen) by where they
 * are: one further on comes first. The weights are Windows' own (textsort_table.h). */
#include "platform.h"
#include "textsort_table.h"

#define MAX_UNITS 1024

typedef struct {
    uint16_t primary[MAX_UNITS];
    uint8_t diacritic[MAX_UNITS], cases[MAX_UNITS];
    uint16_t special_pos[MAX_UNITS];
    uint8_t special[MAX_UNITS];
    int n, ns;
} Key;

static void make_key(const char *s, int ignore_case, Key *k)
{
    k->n = k->ns = 0;
    for (const uint8_t *p = (const uint8_t *)s; *p; p++) {
        uint8_t c = *p;
        if (g_sort[c].special) {
            if (k->ns < MAX_UNITS) {
                k->special_pos[k->ns] = (uint16_t)k->n;
                k->special[k->ns++] = g_sort[c].special;
            }
            continue;
        }
        for (int u = 0; u < 2 && g_sort[c].primary[u] && k->n < MAX_UNITS; u++) {
            k->primary[k->n] = g_sort[c].primary[u];
            k->diacritic[k->n] = g_sort[c].diacritic[u];
            k->cases[k->n] = ignore_case ? g_sort[c].cases_ic[u] : g_sort[c].cases[u];
            k->n++;
        }
    }
}

static int cmp16(const uint16_t *a, int na, const uint16_t *b, int nb)
{
    for (int i = 0; i < na && i < nb; i++)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return na == nb ? 0 : na < nb ? -1 : 1;
}

static int cmp8(const uint8_t *a, int na, const uint8_t *b, int nb)
{
    for (int i = 0; i < na && i < nb; i++)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return na == nb ? 0 : na < nb ? -1 : 1;
}

int plat_text_compare(const char *a, const char *b, int ignore_case)
{
    Key ka, kb; /* (14 KB) */
    int r;
    make_key(a ? a : "", ignore_case, &ka);
    make_key(b ? b : "", ignore_case, &kb);
    if ((r = cmp16(ka.primary, ka.n, kb.primary, kb.n)) != 0)
        return r;
    if ((r = cmp8(ka.diacritic, ka.n, kb.diacritic, kb.n)) != 0)
        return r;
    if ((r = cmp8(ka.cases, ka.n, kb.cases, kb.n)) != 0)
        return r;
    for (int i = 0; i < ka.ns && i < kb.ns; i++) {
        if (ka.special_pos[i] != kb.special_pos[i]) /* (the later one first) */
            return ka.special_pos[i] > kb.special_pos[i] ? -1 : 1;
        if (ka.special[i] != kb.special[i])
            return ka.special[i] < kb.special[i] ? -1 : 1;
    }
    return ka.ns == kb.ns ? 0 : ka.ns < kb.ns ? -1 : 1;
}

int plat_char_lower(int c) { return g_lower[(uint8_t)c]; }
