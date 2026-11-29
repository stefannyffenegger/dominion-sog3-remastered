/* The game logic, 0x10026aac-0x10028549: writing a scenario's description (.sdl) file for
 * the map editor's save, and the order its units are written in. Not reached by a test. */
#include "iso_core.h"
#include "aiglue.h"
#include "sdlsave.h"
#include "terrain.h"

#define S(a) ((const char *)ORIG_PTR(a))
#define g_strcpy ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c70)
#define g_strncpy ORIG(char *(__cdecl *)(char *, const char *, uint32_t), 0x100f5430)
#define g_strlen ORIG(uint32_t(__cdecl *)(const char *), 0x100f5750)
#define g_strcmp ORIG(int(__cdecl *)(const char *, const char *), 0x100f53a0)
#define g_strstr ORIG(char *(__cdecl *)(const char *, const char *), 0x100f6aa0)
#define g_memset ORIG(void *(__cdecl *)(void *, int, uint32_t), 0x100f4c10)
#define g_qsort ORIG(void(__cdecl *)(void *, uint32_t, uint32_t, int32_t(__cdecl *)(const int16_t *, const int16_t *)), 0x100f57d0)
#define g_fseek ORIG(int(__cdecl *)(void *, long, int), 0x100f6d80)
#define g_fgets ORIG(char *(__cdecl *)(char *, int, void *), 0x100f6c30)
#define g_fclose ORIG(int(__cdecl *)(void *), 0x100f5e60)
#define message_box ORIG(int(__cdecl *)(int, const char *, const char *, int), 0x1005c515)
#define UNIT(k) (I(uint8_t **, ISO_UNITS)[k])

/* the text in `line`, written out; the number of bytes written */
static LONG put(HMMIO f, const char *line) { return mmioWrite(f, line, (LONG)g_strlen(line)); }

/* a C string field (+off) of the game state, or `none` */
static const char *or_none(int32_t off, uint32_t none) { return I(const char *, off) ? I(const char *, off) : S(none); }

/* 0x10028308: the order units are written in (a qsort comparison of unit ids): empty slots
 * last, mobile units (+0x10 below 0x40) after structures, then by player (+0x14), group
 * (+0x15) and the AI record's +6 */
int32_t __cdecl unit_save_order(const int16_t *a, const int16_t *b)
{
    if (*a < 1)
        return 1;
    if (*b < 1)
        return -1;
    uint8_t *ua = UNIT(*a), *ub = UNIT(*b);
    int mobile_b = P(int32_t, ub, 0x10) < 0x40;
    if (P(int32_t, ua, 0x10) < 0x40) {
        if (!mobile_b)
            return 1;
    } else if (mobile_b) {
        return -1;
    }
    if (P(uint8_t, ua, 0x14) != P(uint8_t, ub, 0x14))
        return P(uint8_t, ua, 0x14) < P(uint8_t, ub, 0x14) ? -1 : 1;
    if (P(uint8_t, ua, 0x15) != P(uint8_t, ub, 0x15))
        return P(uint8_t, ua, 0x15) < P(uint8_t, ub, 0x15) ? -1 : 1;
    uint32_t ka = P(uint32_t, P(uint8_t *, ua, 0x3a1), 6), kb = P(uint32_t, P(uint8_t *, ub, 0x3a1), 6);
    return ka < kb ? -1 : kb < ka ? 1 : 0;
}

/* 0x10026aac: writes the description file for map `map` (its name with .sdl for the
 * .wxm or .wxp extension) for `players` players of `races`. Outside the game (+0x154
 * clear) a .wxp save asks whether to analyse the terrain first (cancel: nothing is written,
 * result 1). It writes the mission info (+0x1918/+0x191c/+0x1914 build info, the three
 * cinematics +0x1908, the briefing wave +0x18d8 and up to 29 briefing lines +0x1864),
 * GAME_INIT (the map, the next scenario +0x1928, the players: computer postures
 * (+0x2dfd), races, colours, tech levels (+0xdaa6), men and material), the terrain
 * analysis (`ta_write`) when asked for, AI_INIT with the energy wells (40 of 0x2b bytes
 * at +0x1097) and the units in `unit_save_order` (+0xd67a sorted in place) grouped into
 * bases and groups, then each AI rule set from its temporary file (_AITemp0-8), or a
 * default rule set 0 (won/lost) without the first. 0 when the file can't be made or a unit
 * line can't be written, else 1. The original copies the names into 20-byte buffers with
 * 19 characters at most and no terminator of its own; here the buffers start zeroed. */
int32_t __cdecl sdl_save(const char *map, int32_t is_wxm, int32_t players, const int32_t *races)
{
    char path[256], line[256], buf[0x400], caption[128];
    char author[20] = {0}, version[20] = {0}, date[20] = {0}, wav[20] = {0}, cine[3][20] = {{0}};
    char posture[20] = {0}, race[20] = {0}, tech[20] = {0}, level[20] = {0}, act[20] = {0}, pad[20] = {0},
         difficulty[32] = {0};
    int32_t answer = 6, ruleset[9];
    if (!I(int32_t, 0x154)) {
        if (!is_wxm) {
            wsprintfA(path, S(0x10134a30), map);
            answer = message_box(0, path, S(0x10134a54), 3);
            if (answer == 2)
                return 1;
        } else {
            answer = 7;
        }
    }
    g_strcpy(path, map);
    char *ext = g_strstr(path, S(is_wxm ? 0x10134a60 : 0x10134a68));
    if (!ext)
        return 0;
    g_strncpy(ext + 1, S(0x10134a70), 3);
    HMMIO f = mmioOpenA(path, NULL, 0x1001);
    if (!f)
        return 0;
    wsprintfA(line, S(0x10134a74));
    put(f, line);
    g_strncpy(author, or_none(0x1918, 0x10134a98), 0x13);
    g_strncpy(version, or_none(0x191c, 0x10134aa8), 0x13);
    g_strncpy(date, or_none(0x1914, 0x10134ab0), 0x13);
    g_strncpy(wav, or_none(0x18d8, 0x10134abc), 0x13);
    for (int i = 0; i < 3; i++)
        g_strncpy(cine[i], or_none(0x1908 + i * 4, 0x10134ac8), 0x13);
    wsprintfA(line, S(0x10134ad0), author, version, date);
    put(f, line);
    wsprintfA(line, S(0x10134afc), cine[0], cine[1], cine[2]);
    put(f, line);
    wsprintfA(line, S(0x10134b24), wav);
    put(f, line);
    int32_t lines = 1;
    while (I(int32_t, 0x1860 + lines * 4) && lines < 0x1e)
        lines++;
    if (lines > 1) {
        wsprintfA(line, S(0x10134b44), lines - 1);
        put(f, line);
    }
    for (int32_t i = 1; i < lines; i++) {
        const char *t = I(const char *, 0x1860 + i * 4);
        wsprintfA(line, S(0x10134b70), g_strcmp(t, S(0x10134b68)) ? t : S(0x10134b6c));
        put(f, line);
    }
    wsprintfA(line, S(0x10134b78));
    put(f, line);
    wsprintfA(line, S(0x10134b88), map);
    put(f, line);
    if (I(int32_t, 0x1928)) {
        wsprintfA(line, S(0x10134b9c), I(const char *, 0x1928));
        put(f, line);
    }
    wsprintfA(line, S(0x10134bbc), players);
    put(f, line);
    for (int32_t p = 1; p < players; p++) {
        static const uint32_t postures[4] = {0x10134bfc, 0x10134c10, 0x10134c24, 0x10134c38};
        uint8_t k = *I(uint8_t *, p * ISO_PLAYER_SIZE + 0x2dfd);
        if (k < 4)
            g_strcpy(posture, S(postures[k]));
        wsprintfA(line, S(0x10134c4c), p, posture);
        put(f, line);
    }
    for (int32_t p = 0; p < players; p++) {
        static const uint32_t names[4] = {0x10134ca8, 0x10134cb0, 0x10134cb8, 0x10134cc0};
        wsprintfA(line, S(0x10134c8c), p);
        put(f, line);
        if ((uint32_t)races[p] < 4)
            g_strcpy(race, S(names[races[p]]));
        wsprintfA(line, S(0x10134cc8), p, race);
        put(f, line);
        wsprintfA(line, S(0x10134d0c), p, I(int32_t, p * ISO_PLAYER_SIZE + 0x1ba2));
        put(f, line);
        if (I(uint8_t, 0xdaa6 + p) < 0x15)
            wsprintfA(tech, S(0x10134d58), I(uint8_t, 0xdaa6 + p));
        else
            g_strcpy(tech, S(0x10134d5c));
        wsprintfA(line, S(0x10134d6c), p, tech);
        put(f, line);
        wsprintfA(line, S(0x10134db0), p, I(int32_t, 0xd9e6 + p * 4), I(int32_t, 0xda46 + p * 4),
                  I(int32_t, 0xda06 + p * 4), I(int32_t, 0xda66 + p * 4), I(int32_t, 0xda26 + p * 4),
                  I(int32_t, 0xda86 + p * 4));
        put(f, line);
    }
    if (answer == 6) {
        wsprintfA(line, S(0x10134e24));
        put(f, line);
        ta_write(f);
    }
    wsprintfA(line, S(0x10134e4c));
    put(f, line);
    wsprintfA(line, S(0x10134e58));
    put(f, line);
    for (int i = 0; i < 0x28; i++) {
        uint8_t *w = g_iso + i * 0x2b;
        if (P(uint8_t, w, 0x10ab)) {
            wsprintfA(line, S(0x10134e74), P(int32_t, w, 0x109b), P(int32_t, w, 0x109f), P(int32_t, w, 0x10a3),
                      P(int32_t, w, 0x10a7), P(int32_t, w, 0x10b2));
            put(f, line);
        }
    }
    wsprintfA(line, S(0x10134e9c));
    put(f, line);
    g_qsort(I(void *, 0xd67a), I(uint32_t, 0x1b43), 4, unit_save_order);
    uint32_t prev_group = 1, group = 1, prev_owner = 0xffffffff, owner = 0;
    int moving = 0, first_moving = 0;
    for (uint16_t k = 0; (int32_t)k < I(int32_t, 0x1b43); k++) {
        uint16_t id = (uint16_t)I(uint32_t *, 0xd67a)[k];
        uint8_t *u;
        if (!id || !(u = UNIT(id)))
            continue;
        if (!moving && P(int32_t, u, 0x10) < 0x40) {
            first_moving = 1;
            moving = 1;
            prev_owner = 0xffffffff;
            if (prev_group != 1)
                prev_group = 0xffffffff;
        }
        group = P(uint8_t, u, 0x15);
        owner = P(uint8_t, u, 0x14);
        if (prev_group != 1 && (group != prev_group || owner != prev_owner)) {
            wsprintfA(line, S(!moving || first_moving ? 0x10134eb8 : 0x10134ec8));
            put(f, line);
        }
        if (first_moving) {
            first_moving = 0;
            wsprintfA(line, S(0x10134ed8));
            put(f, line);
        }
        if (group == 1 || (group == prev_group && owner == prev_owner)) {
            if (owner != prev_owner) {
                wsprintfA(line, S(moving ? 0x10134f54 : 0x10134f7c), owner);
                put(f, line);
            }
        } else {
            wsprintfA(line, S(moving ? 0x10134ef4 : 0x10134f24), owner, group, owner);
            put(f, line);
        }
        prev_group = group;
        prev_owner = owner;
        static const uint32_t diffs[6] = {0x1013500c, 0x10134fe8, 0x10134ffc, 0x10134fa0, 0x10134fb8, 0x10134fd0};
        uint8_t dk = *P(uint8_t *, u, 0x3a1);
        g_strcpy(difficulty, S(dk >= 1 && dk <= 5 ? diffs[dk] : diffs[0]));
        if (P(uint8_t, u, 0x30) == 1)
            g_strcpy(level, S(0x10135028));
        else if (P(uint8_t, u, 0x30) == 2)
            g_strcpy(level, S(0x1013501c));
        uint8_t ak = P(uint8_t, P(uint8_t *, u, 0x3a1), 5);
        g_strcpy(act, S(ak == 1 ? 0x10135030 : ak == 2 ? 0x1013503c : 0x10135048));
        g_strcpy(pad, S(P(uint32_t, u, 0x3e) >> 11 & 1 ? 0x1013504c : 0x1013505c));
        wsprintfA(line, S(0x10135060), P(uint8_t, u, 0x14), P(int32_t, u, 0xc), P(uint8_t, u, 0x79), P(uint8_t, u, 0x2b),
                  act, pad, P(int16_t, u, 0x52), P(int16_t, u, 0x54), level, difficulty);
        if (!put(f, line)) {
            mmioClose(f, 0);
            DebugStr(S(0x10135098));
            return 0;
        }
    }
    if (!I(int32_t, 0x1b43)) {
        wsprintfA(line, S(0x101350b4));
        put(f, line);
    } else if (owner != prev_owner || prev_group != 1) {
        wsprintfA(line, S(moving ? 0x101350bc : 0x101350cc));
        put(f, line);
    }
    for (int k = 0; k < 9; k++) {
        void *t = ai_temp_file(k, 0xf);
        ruleset[k] = 0;
        if (!t) {
            wsprintfA((char *)(g_iso + 0xdea), S(0x101350dc), k);
            DebugStr((const char *)(g_iso + 0xdea));
            wsprintfA(caption, S(0x101350f8), k);
            message_box(0, (const char *)(g_iso + 0xdea), caption, 0);
            continue;
        }
        g_fseek(t, 0, 0);
        g_memset(buf, 0, 0x400);
        g_fgets(buf, 0x400, t);
        if (!buf[0])
            continue; /* (the file stays open, as in the original) */
        g_fseek(t, 0, 0);
        wsprintfA(line, S(0x10135118), k);
        put(f, line);
        while (!(P(uint32_t, t, 0xc) & 0x10)) { /* the C library's end-of-file flag */
            ruleset[k] = 1;
            g_memset(buf, 0, 0x400);
            g_fgets(buf, 0x400, t);
            put(f, buf);
        }
        g_fclose(t);
        wsprintfA(line, S(0x1013512c));
        put(f, line);
    }
    if (!ruleset[0]) {
        static const uint32_t def[6] = {0x10135130, 0x10135148, 0x10135190, 0x101351c8, 0x101351d8, 0x101351ec};
        for (int i = 0; i < 6; i++) {
            wsprintfA(line, S(def[i]));
            put(f, line);
        }
    }
    mmioClose(f, 0);
    return 1;
}
