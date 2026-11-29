/* The game logic, 0x1005cc4a-0x1005ced1: times and numbers as text for the scripts. Not
 * reached by a test. */
#include "iso_core.h"
#include "textfmt.h"

#define g_strcpy ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c70)
#define g_strrev ORIG(char *(__cdecl *)(char *), 0x100f7460)

/* 0x1005cc4a: milliseconds as hours, minutes and seconds */
void __cdecl time_split(uint32_t ms, uint32_t *h, uint32_t *m, uint32_t *s)
{
    uint32_t mins = ms / 1000 / 60;
    *h = mins / 60;
    *m = mins % 60;
    *s = ms / 1000 % 60;
}

/* 0x1005ccb0 (exported): the elapsed game time (+0x1093) as "hh:mm" (hours mod 100), with
 * `seconds` "hh:mm.ss", into script variable `var` */
void __cdecl IsoGetElapsedTimeStringC(uint8_t *iso, uint32_t var, int32_t seconds)
{
    g_iso = iso;
    char *out = RtGetVariableString(I(void *, ISO_APP), var);
    uint32_t h = 0, m = 0, s = 0;
    char t[9];
    time_split(I(uint32_t, 0x1093), &h, &m, &s);
    if ((int32_t)h > 99)
        h = (uint32_t)((int32_t)h % 100);
    t[0] = (char)((int32_t)h / 10 + '0');
    t[1] = (char)((int32_t)h % 10 + '0');
    t[2] = ':';
    t[3] = (char)((int32_t)m / 10 + '0');
    t[4] = (char)((int32_t)m % 10 + '0');
    if (!seconds) {
        t[5] = 0;
    } else {
        t[5] = '.';
        t[6] = (char)((int32_t)s / 10 + '0');
        t[7] = (char)((int32_t)s % 10 + '0');
        t[8] = 0;
    }
    g_strcpy(out, t);
}

/* 0x1005cdc8 (exported): `n` with commas between thousands into script variable `var`.
 * For a negative number the original builds its digits from the second byte of a buffer
 * whose first byte it never sets (and its digits come out below '0'), so the result
 * depends on what was on the stack; ours zeroes that byte, giving an empty text. */
void __cdecl IsoFormatCommaNumberStringC(uint8_t *iso, uint32_t var, int32_t n)
{
    g_iso = iso;
    char *out = RtGetVariableString(I(void *, ISO_APP), var);
    if (!out)
        return;
    char buf[16] = {0};
    int32_t at = 0, count = 0, v = n;
    if (n < 0) {
        out[0] = '-';
        at = 1;
    }
    do {
        if (count && count % 3 == 0)
            buf[at++] = ',';
        buf[at++] = (char)(v % 10 + '0');
        v /= 10;
        count++;
    } while (v);
    if (n < 0)
        out[at++] = '-';
    buf[at] = 0;
    g_strcpy(out, g_strrev(buf));
}
