/* sortdump.exe: Windows' sort keys (LCMapStringA with LCMAP_SORTKEY, the user's locale) of
 * every Windows-1252 character, with and without NORM_IGNORECASE, and CharLowerA of each;
 * for tools/mksorttable.py, which makes src/platform/textsort_table.h. Run under Wine. */
#include <windows.h>
#include <stdio.h>

int main(void)
{
    printf("locale %lx acp %u\n", (unsigned long)GetUserDefaultLCID(), GetACP());
    for (int c = 1; c < 256; c++) {
        char s[2] = {(char)c, 0};
        for (int ic = 0; ic < 2; ic++) {
            unsigned char key[64];
            int n = LCMapStringA(LOCALE_USER_DEFAULT, LCMAP_SORTKEY | (ic ? NORM_IGNORECASE : 0), s, 1, (char *)key, sizeof key);
            printf("%d %d", c, ic);
            for (int i = 0; i < n; i++)
                printf(" %02x", key[i]);
            printf("\n");
        }
        printf("%d lower %d\n", c, (int)(unsigned char)(uintptr_t)CharLowerA((char *)(uintptr_t)(unsigned char)c));
    }
    return 0;
}
