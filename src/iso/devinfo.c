/* The game logic, 0x10054b89 on: the developers' information boxes (exported, for a
 * debugging key or script): a selected unit's state, the players' figures. Not reached by
 * a test. */
#include "iso_core.h"
#include "centretext.h"
#include "groups.h"
#include "movement.h"
#include "playerinfo.h"
#include "rendezvous.h"
#include "unitinfo.h"
#include "loop.h"
#include "rendezvous.h"
#include "status.h"
#include "tilepos.h"
#include "patrol.h"
#include "devinfo.h"

#define S(a) ((const char *)ORIG_PTR(a))
#define g_strcat ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c80)
#define message_box ORIG(int(__cdecl *)(int, const char *, const char *, int), 0x1005c515)
#define unit_type_name ORIG(const char *(__cdecl *)(int32_t, void *), 0x1009ddd0)
#define STATE_NAME(s) S(0x1013a640 + (s) * 24) /* 24 bytes a name */
#define ACTION_NAME(a) S(0x1013ae08 + (a) * 24)
/* "TRUE" or "FALSE": the original keeps a separate pair of strings for every field */
#define TF(cond, t) S((cond) ? (t) : (t) + 8)

/* 0x10054b89: a name for one of unit `id`'s fields: 0 its redraw (+0x2d: REDRAW_OFF, ONCE,
 * ON), 1 its path (+0x7d: PATH_OFF, CALC, RECALC, ADJ_SEQ), 3 its side (+0x16), 4 its AI
 * movement (+0x195: AI_ROTATING, NEWPATH, STOPPING); otherwise an empty string */
const char *__cdecl unit_flag_name(uint32_t id, uint8_t which)
{
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id & 0xffff];
    switch (which) {
    case 0:
        switch (P(int8_t, u, 0x2d)) {
        case 1:
            return S(0x1013dbe4);
        case 2:
            return S(0x1013dbf0);
        case 4:
            return S(0x1013dbfc);
        }
        break;
    case 1:
        switch (P(uint8_t, u, 0x7d)) {
        case 1:
            return S(0x1013dc08);
        case 2:
            return S(0x1013dc14);
        case 4:
            return S(0x1013dc20);
        case 8:
            return S(0x1013dc2c);
        }
        break;
    case 3:
        switch (P(uint8_t, u, 0x16)) {
        case 0:
            return S(0x1013dc3c);
        case 1:
            return S(0x1013dc4c);
        case 2:
            return S(0x1013dc44);
        case 3:
            return S(0x1013dc54);
        }
        break;
    case 4:
        switch (P(int8_t, u, 0x195)) {
        case 1:
            return S(0x1013dc5c);
        case 2:
            return S(0x1013dc68);
        case 4:
            return S(0x1013dc74);
        }
        break;
    }
    return S(0x1013dc80);
}

/* 0x10054dc7 (exported): a message box with everything about the first unit of the first
 * group selected (+0x1b23, +0x193c), the game paused meanwhile: its id, type, player,
 * place, level; its states, health, group, side, sight; its path and AI fields (two
 * layouts, network or not), and the nearest safe key terrain. The elapsed clock restarts
 * afterwards. 0 without a unit, else 1 */
int32_t __cdecl IsoShowSelectedUnitInfoC(uint8_t *iso)
{
    g_iso = iso;
    int32_t sel = -1;
    for (int32_t i = 0; i < 8; i++)
        if (I(int32_t, 0x1b23 + i * 4) == 1) {
            sel = i;
            break;
        }
    if (sel == -1)
        return 0;
    uint16_t id = *I(uint16_t *, 0x193c + sel * 4);
    uint8_t *u;
    if (!id || !(u = I(uint8_t **, ISO_UNITS)[id]))
        return 0;
    IsoPauseGame(iso, 1, 1);
    int16_t rec = P(int16_t, u, 0x1b1);
    int32_t kt = kt_nearest_held(id, 0), row = -1, col = -1;
    if (kt >= 0) {
        row = kt >> (I(uint8_t, 0xc2f5) & 0x1f);
        col = (I(uint16_t, 0xc2fd) - 1) & kt;
    }
    static char title[0x80], text[0x800], more[0x800];
    wsprintfA(title, S(0x1013dc84), id, P(int32_t, u, 0xc), P(uint8_t, u, 0x14), P(int16_t, u, 0x52), P(int16_t, u, 0x54),
              P(int16_t, u, 0x66));
    const char *chain = P(int8_t, u, 0x14d) >= 0 ? STATE_NAME(P(int8_t, u, 0x14d)) : S(0x1013dce8);
    const char *chain_next = P(int8_t, u, 0x14e) >= 0 ? STATE_NAME(P(int8_t, u, 0x14e)) : S(0x1013dce0);
    uint8_t vis = P(uint8_t, u, 0x2f);
    wsprintfA(text, S(0x1013dcf0), STATE_NAME(P(uint8_t, u, 0x147)), STATE_NAME(P(uint8_t, u, 0x148)), chain, chain_next,
              ACTION_NAME(P(uint8_t, u, 0x196)), ACTION_NAME(P(uint8_t, u, 0x197)), P(int16_t, u, 0xd6),
              (int16_t)unit_max_health(u, 0), P(uint32_t, u, 0x3e) >> 2 & 1, P(uint8_t, u, 0x15), unit_flag_name(id, 3),
              unit_flag_name(id, 0), P(uint8_t, u, 0x2b), P(uint8_t, u, 0x2c), P(uint8_t, u, 0x30), P(uint8_t, u, 0x79),
              P(uint8_t, u, 0x7a), P(int16_t, u, 0x6c), P(int16_t, u, 0x6e), P(int16_t, u, 0xbe), P(int16_t, u, 0xc0),
              unit_flag_name(id, 1), vis >> 7 & 1, vis >> 6 & 1, vis >> 5 & 1, vis >> 4 & 1, vis >> 3 & 1, vis >> 2 & 1,
              vis >> 1 & 1, vis & 1);
    uint32_t f = P(uint32_t, u, 0x10e), fl = P(uint32_t, u, 0x3e);
    uint16_t a = P(uint16_t, u, 0x193);
    if (I(int32_t, 0x175)) {
        wsprintfA(more, S(0x1013df10), P(uint16_t, u, 0x145), unit_flag_name(id, 2), P(int16_t, u, 0x113), P(int16_t, u, 0x119),
                  P(int16_t, u, 0x11b), f >> 2 & 1, f >> 1 & 1, TF(f >> 14 & 1, 0x1013df00), P(uint16_t, u, 0x17d),
                  P(uint16_t, u, 0x18b), TF(a & 1, 0x1013def0), unit_flag_name(id, 4), P(int16_t, u, 0x1a1),
                  TF(fl >> 4 & 1, 0x1013dee0), f >> 13 & 1, f >> 30 & 1, f >> 24 & 1, kt, row, col, unit_group_entry(id),
                  TF(a >> 2 & 1, 0x1013ded0), TF(a >> 4 & 1, 0x1013dec0), TF(fl >> 12 & 1, 0x1013deb0),
                  TF(f >> 26 & 1, 0x1013dea0), TF(P(uint8_t, u, 0x112) & 1, 0x1013de90), TF(f >> 5 & 1, 0x1013de80),
                  TF(f >> 4 & 1, 0x1013de70), P(int16_t, u, 0x42));
    } else {
        wsprintfA(more, S(0x1013e25c), P(uint16_t, u, 0x145), unit_flag_name(id, 2), P(int16_t, u, 0x113), P(int16_t, u, 0x119),
                  P(int16_t, u, 0x11b), f >> 2 & 1, f >> 1 & 1, TF(f >> 14 & 1, 0x1013e24c), P(uint16_t, u, 0x17d),
                  P(uint16_t, u, 0x18b), TF(a & 1, 0x1013e23c), unit_flag_name(id, 4), P(int16_t, u, 0x1a1),
                  TF(fl >> 4 & 1, 0x1013e22c), f >> 13 & 1, f >> 30 & 1, f >> 24 & 1, kt, row, col, unit_group_entry(id),
                  P(uint16_t, u, 0x1ab), TF(a >> 1 & 1, 0x1013e21c), TF(a >> 2 & 1, 0x1013e20c), TF(a >> 4 & 1, 0x1013e1fc), rec,
                  TF(fl >> 12 & 1, 0x1013e1ec), TF(f >> 26 & 1, 0x1013e1dc), TF(P(uint8_t, u, 0x112) & 1, 0x1013e1cc),
                  TF(f >> 4 & 1, 0x1013e1bc), TF(P(int16_t, u, 0x42) == 1, 0x1013e1ac));
    }
    g_strcat(text, more);
    message_box(0, text, title, 0);
    I(uint32_t, 0xd7fb) = timeGetTime();
    IsoPauseGame(iso, 0, 1);
    return 1;
}

#define g_strcpy ORIG(char *(__cdecl *)(char *, const char *), 0x100f4c70)
#define PL(p, type, off) I(type, (p) * ISO_PLAYER_SIZE + (off))

/* a message box with the game paused; the elapsed clock restarts afterwards */
static void dev_box(uint8_t *iso, const char *text, const char *title)
{
    message_box(0, text, title, 0);
    I(uint32_t, 0xd7fb) = timeGetTime();
    IsoPauseGame(iso, 0, 1);
}

/* 0x10055843 (exported): a box with the first computer player's (+0x1b69 2) unit counts
 * (+0x1b8b, +0x1b8f, +0x1b93), men, material and tech level */
void __cdecl IsoShowComputerPlayerInfoC(uint8_t *iso)
{
    g_iso = iso;
    uint32_t p = 0xffffffff;
    for (uint8_t i = 0; i < 8; i++)
        if (I(int32_t, i * ISO_PLAYER_SIZE + 0x1b69) == 2) {
            p = i;
            break;
        }
    if (p == 0xffffffff)
        return;
    IsoPauseGame(iso, 1, 1);
    static char title[0x80], text[0x800];
    wsprintfA(title, S(0x1013e55c), p);
    wsprintfA(text, S(0x1013e578), PL(p, int32_t, 0x1b8b), PL(p, int32_t, 0x1b8f), PL(p, int32_t, 0x1b93), PL(p, int32_t, 0x1b97),
              PL(p, int32_t, 0x1b9b), PL(p, uint8_t, 0x1baa));
    dev_box(iso, text, title);
}

/* 0x10055a3c (exported): a box with every player's men and material */
void __cdecl IsoShowAllMenMaterialC(uint8_t *iso)
{
    g_iso = iso;
    IsoPauseGame(iso, 1, 1);
    static char title[0x80], text[0x800];
    char line[80];
    wsprintfA(title, S(0x1013e5e4));
    g_strcpy(text, S(0x1013e5f4));
    for (uint8_t p = 0; p < 8; p++) {
        wsprintfA(line, S(0x1013e5f8), p, PL(p, int32_t, 0x1b97), PL(p, int32_t, 0x1b9b));
        g_strcat(text, line);
    }
    dev_box(iso, text, title);
}

/* 0x10055b73 (exported): a box with each player's name, unit count (+0x1b8b), losses
 * (+0x2eab) and kills (+0x2eff); at the host also +0x2fc0 */
void __cdecl IsoShowAllPlayerInfoC(uint8_t *iso)
{
    g_iso = iso;
    IsoPauseGame(iso, 1, 1);
    static char title[0x80], text[0x800];
    char line[80];
    wsprintfA(title, S(0x1013e644));
    g_strcpy(text, S(0x1013e650));
    for (uint8_t p = 0; (int32_t)p < I(int32_t, 0x1b1f); p++) {
        const char *name = (const char *)(g_iso + p * ISO_PLAYER_SIZE + 0x1b6d);
        if (!I(int32_t, 0x148))
            wsprintfA(line, S(0x1013e688), name, PL(p, int32_t, 0x1b8b), PL(p, uint16_t, 0x2eab), PL(p, uint16_t, 0x2eff));
        else
            wsprintfA(line, S(0x1013e654), name, PL(p, int32_t, 0x1b8b), PL(p, uint16_t, 0x2eab), PL(p, uint16_t, 0x2eff),
                      PL(p, int32_t, 0x2fc0));
        g_strcat(text, line);
    }
    dev_box(iso, text, title);
}

#define bf_width ORIG(int32_t(__cdecl *)(void *, uint32_t, uint32_t, uint32_t), 0x101120c2) /* BFStringPixelWidth */
#define capture_frame ORIG(void(__cdecl *)(void *, const char *, int32_t), 0x100f490a) /* RtCaptureFrame */
#define g_strlen ORIG(uint32_t(__cdecl *)(const char *), 0x100f5750)

/* 0x10055e35 (exported): a text field's string `str_id` gets character `c` added: while
 * the text drawn (`BFStringPixelWidth`) plus `extra` is wider than `width`, its first
 * character goes. The new length (before `c`) goes to `*len`; the result is the width
 * plus `extra`. The original builds the new text in a stack buffer that only the
 * shifting fills: when nothing had to go, `c` is added to whatever that buffer held
 * (see HIDDEN_AND_UNUSED.md). Ours starts the buffer with the text itself. */
int32_t __cdecl IsoShiftChars(uint8_t *iso, uint32_t str_id, int32_t width, uint32_t a, uint32_t b, int32_t extra, char c,
                              uint32_t *len)
{
    g_iso = iso;
    char *s = (char *)RtGetString(I(void *, ISO_APP), str_id);
    char buf[0x100];
    g_strcpy(buf, s);
    int32_t w = bf_width(I(void *, 0x1812), str_id, a, b), total;
    while (width < (total = extra + w)) {
        int32_t n = (int32_t)g_strlen(s) - 1;
        for (int32_t i = 0; i < n; i++) {
            buf[i + 1] = 0;
            buf[i] = s[i + 1];
        }
        g_strcpy(s, buf);
        w = bf_width(I(void *, 0x1812), str_id, a, b);
    }
    uint32_t n = g_strlen(buf);
    *len = n;
    buf[n + 1] = 0;
    buf[n] = c;
    g_strcpy(s, buf);
    return total;
}

/* 0x10055f9f (exported): following a unit on or off. With `on` (and not following
 * already, +0x144) and exactly one unit selected, the view jumps to it and follows it
 * (+0x17bb); otherwise "Select a unit to follow" or "Select a single unit to follow"
 * shows. 1 when following, else 0 (and following stops) */
int32_t __cdecl IsoSetFollowUnitC(uint8_t *iso, int32_t on)
{
    g_iso = iso;
    if (!on || I(int32_t, 0x144)) {
        I(int32_t, 0x144) = 0;
        return 0;
    }
    int32_t n = 0, g = 0;
    for (int32_t i = 0; i < 8; i++)
        if (I(int32_t, 0x1b23 + i * 4) > 0) {
            n += I(int32_t, 0x1b23 + i * 4);
            g = i;
        }
    if (n == 1) {
        uint16_t id = *I(uint16_t *, 0x193c + g * 4);
        uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
        if (!id || !u) {
            I(int32_t, 0x144) = 0;
            return 0;
        }
        view_scroll_to(P(int16_t, u, 0x52), P(int16_t, u, 0x54));
        I(uint16_t, 0x17bb) = id;
        I(int32_t, 0x144) = 1;
        return 1;
    }
    status_text(S(I(int32_t, 0x1b23 + I(int32_t, 0x1b65) * 4) ? 0x1013e6c8 : 0x1013e6b0), 2000);
    I(int32_t, 0x144) = 0;
    return 0;
}

/* 0x10056144 (exported): screen capture on or off (+0x24); switching on with a new set
 * number (+0xa18) starts its count (+0xa16) again */
void __cdecl IsoEnableCaptureModeC(uint8_t *iso, int32_t on, uint32_t set)
{
    g_iso = iso;
    if (on && I(uint16_t, 0xa18) != set) {
        I(uint16_t, 0xa16) = 0;
        I(uint16_t, 0xa18) = (uint16_t)set;
    }
    I(int32_t, 0x24) = on;
}

/* 0x100561a7 (exported): the screen goes to DOMInnnn.bmp (the set x 1000 plus the count),
 * the display is drawn, and "Screen captured to ..." shows */
void __cdecl IsoCaptureScreenC(uint8_t *iso)
{
    g_iso = iso;
    int32_t n = I(uint16_t, 0xa16) + I(uint16_t, 0xa18) * 1000;
    char text[0x100];
    capture_frame(I(void *, ISO_APP), S(0x1013e6e8), n);
    IsoDisplayLoop(g_iso);
    wsprintfA(text, S(0x1013e6f0), n);
    show_text(text, 1);
    I(uint16_t, 0xa16)++;
}

/* 0x1005649f (exported): a player's figure: 0 units (+0x1b8b), 1 men, 2 material, 3 side
 * (+0x1b9f), 4 colour (+0x1ba2), 5 tech level, 6 +0x2dc3, 7 +0x2dc7; 0x10 copies its name
 * into string `str_id` and gives its length; -1 otherwise */
int32_t __cdecl IsoGetPlayerInfoC(uint8_t *iso, int32_t p, uint32_t what, uint32_t str_id)
{
    g_iso = iso;
    switch (what) {
    case 0:
        return PL(p, int32_t, 0x1b8b);
    case 1:
        return PL(p, int32_t, 0x1b97);
    case 2:
        return PL(p, int32_t, 0x1b9b);
    case 3:
        return PL(p, uint8_t, 0x1b9f);
    case 4:
        return PL(p, int32_t, 0x1ba2);
    case 5:
        return PL(p, uint8_t, 0x1baa);
    case 6:
        return PL(p, int32_t, 0x2dc3);
    case 7:
        return PL(p, int32_t, 0x2dc7);
    case 0x10: {
        char *s = (char *)RtGetString(I(void *, ISO_APP), str_id);
        if (!s)
            return -1;
        g_strcpy(s, (const char *)(g_iso + p * ISO_PLAYER_SIZE + 0x1b6d));
        return (int32_t)g_strlen(s);
    }
    }
    return -1;
}

/* 0x10056a0f (exported): a box about the sector under the mouse (the map point from
 * +0xcd82/+0xcd86, the view +0xd76d/+0xd771 and +0xd709/+0xd71e, divided by 256): its unit
 * count, units, access count, building, unit and hot spot bits, recon flag and the local
 * player's standing there (`sector_balance`). The text's format has a line meant to be
 * left out ("//    units ...") that still takes four numbers, so every value after the
 * first lands one line late and the last four come from the stack; ours passes 0 for
 * those (see HIDDEN_AND_UNUSED.md). 0 outside the sector grid, else 1 */
int32_t __cdecl IsoShowSelectedSectorInfoC(uint8_t *iso)
{
    g_iso = iso;
    uint8_t me = I(uint8_t, 0x1b65);
    int32_t mx = I(int32_t, 0xcd82) + I(int32_t, 0xd76d) + I(int32_t, 0xd709);
    int32_t my = I(int32_t, 0xd71e) + I(int32_t, 0xcd86) + I(int32_t, 0xd771);
    DebugStr(S(0x1013e7ec), mx);
    DebugStr(S(0x1013e800), my);
    IsoPauseGame(iso, 1, 1);
    int32_t col = mx >> 8, sec = ((my >> 8) << (I(uint8_t, 0xc2f5) & 0x1f)) + col, r = 0;
    if (sec >= 0 && sec < I(int32_t, 0xc2f1)) {
        uint8_t *q = I(uint8_t *, 0xc2eb) + sec * 0x1e;
        static char title[0x80], text[0x800];
        wsprintfA(title, S(0x1013e814), sec);
        int32_t bal = sector_balance(sec, me);
        uint8_t b0 = q[0x18], b1 = q[0x19], b2 = q[0x1a];
        wsprintfA(text, S(0x1013e828), P(uint16_t, q, 0), P(uint16_t, q, 2), P(uint16_t, q, 0), P(uint16_t, q, 0x16), b0 >> 7,
                  b0 >> 6 & 1, b0 >> 5 & 1, b0 >> 4 & 1, b0 >> 3 & 1, b0 >> 2 & 1, b0 >> 1 & 1, b0 & 1, b1 >> 7, b1 >> 6 & 1,
                  b1 >> 5 & 1, b1 >> 4 & 1, b1 >> 3 & 1, b1 >> 2 & 1, b1 >> 1 & 1, b1 & 1, b2 >> 7, b2 >> 6 & 1, b2 >> 5 & 1,
                  b2 >> 4 & 1, b2 >> 3 & 1, b2 >> 2 & 1, b2 >> 1 & 1, b2 & 1, q[0x1b], bal, 0, 0, 0, 0);
        message_box(0, text, title, 0);
        I(uint32_t, 0xd7fb) = timeGetTime();
        r = 1;
    }
    IsoPauseGame(iso, 0, 1);
    return r;
}

#define g_strtok ORIG(char *(__cdecl *)(char *, const char *), 0x100f5fc0)

/* 0x1005833c (exported): a session name "name|rest" in string `full_id` is split: string
 * `first_id` gets the part before '|' and `full_id` keeps the rest (from just after the
 * first part and its separator). Without a first part the original copies an unset stack
 * buffer into `full_id`; ours an empty string. 0 when a string is missing, else 1 */
int32_t __cdecl IsoParseSessionNameC(uint8_t *iso, uint32_t full_id, uint32_t first_id)
{
    g_iso = iso;
    char *full = (char *)RtGetString(I(void *, ISO_APP), full_id), *first, *tok, rest[0x80];
    if (!full || !(first = (char *)RtGetString(I(void *, ISO_APP), first_id)))
        return 0;
    rest[0] = 0;
    g_strcpy(first, full);
    tok = g_strtok(first, S(0x1013eabc));
    if (tok) {
        uint32_t n = g_strlen(full), from = g_strlen(tok) + 1, i;
        g_strcpy(rest, S(0x1013eac0));
        for (i = from; i < n; i++)
            rest[i - from] = full[i];
        rest[i - from] = 0;
    }
    g_strcpy(full, rest);
    g_strcpy(first, tok ? tok : S(0x1013eac4));
    return 1;
}

/* 0x100584f3 (exported): "BUILD VERSION: Thu Jul  9 12:46:14 1998" on the status line */
void __cdecl IsoDisplayMapInfoC(uint8_t *iso)
{
    g_iso = iso;
    char text[0x80];
    wsprintfA(text, S(0x1013eae4), S(0x1013eac8));
    status_text(text, 0);
}

#define num_sprites ORIG(int32_t(__stdcall *)(void *), 0x100f4a06)     /* SpriteGetNumSprites */
#define num_msg_sprites ORIG(int32_t(__stdcall *)(void *), 0x100f4a00) /* SpriteGetNumMsgSprites */
#define mem_size ORIG(int32_t(__stdcall *)(void), 0x100f49f4)          /* MemMgrSize */
#define dp_sent ORIG(int32_t(__cdecl *)(uint32_t), 0x101120a4)         /* DPGetSendBytes */
#define dp_received ORIG(int32_t(__cdecl *)(uint32_t), 0x101120aa)     /* DPGetReceiveBytes */

/* 0x10058535 (exported): the "ISO System Info" box: sprites, units, objects, weapons and
 * vectors against their limits, the weapon pool, other ("UFO") sprites, memory, the
 * clocks, pauses, network bytes and roles */
void __cdecl IsoDisplaySpriteUsageC(uint8_t *iso)
{
    g_iso = iso;
    uint32_t paused = I(uint8_t, 0x17e);
    int32_t n = num_sprites(I(void *, 0x181e)), msg = num_msg_sprites(I(void *, 0x181e));
    int32_t ufo = n - I(int32_t, 0x1b43) - I(int32_t, 0x1b4d) - I(uint16_t, 0xd6e7);
    IsoPauseGame(iso, 1, 1);
    static char title[0x80], text[0x800];
    g_strcpy(title, S(0x1013eaf8));
    wsprintfA(text, S(0x1013eb48), n, msg, 2000, I(int32_t, 0x1b43), 0x800, I(int32_t, 0x1b4d), 0x100, I(int32_t, 0xd6df), 0x1000,
              I(int32_t, 0xd697), I(uint16_t, 0xd6e7), ufo, mem_size(), I(int32_t, 0x17dd), I(int32_t, 0xd877), I(int32_t, 0xd863),
              TF(paused == 1, 0x1013eb38), TF(I(uint8_t, 0x180) == 1, 0x1013eb28), dp_sent(I(uint32_t, 0x1816)),
              dp_received(I(uint32_t, 0x1816)), TF(I(int32_t, 0x148) == 1, 0x1013eb18), I(int32_t, 0x15c), I(int32_t, 0x175),
              TF(I(int32_t, 0x10c) == 1, 0x1013eb08));
    dev_box(iso, text, title);
}

/* 0x1005b932 (exported): sprite `res` drawn through colour map 1-5 (0x10141cd8,
 * 0x101418d8, 0x10142cd8, 0x101428d8, 0x101420d8), or none for another number */
void __cdecl IsoSetSpriteColorMapC(uint8_t *iso, uint32_t res, int32_t map)
{
    static const uint32_t maps[5] = {0x10141cd8, 0x101418d8, 0x10142cd8, 0x101428d8, 0x101420d8};
    g_iso = iso;
    void *spr = RtGetResource(I(void *, ISO_APP), res)[1];
    if (!spr)
        return;
    SpriteSetColorMap(I(void *, 0x181e), spr, map >= 1 && map <= 5 ? (uint32_t)(uintptr_t)ORIG_PTR(maps[map - 1]) : 0);
}

/* 0x1005ba6c (exported): a box with the map cell's flags at a screen point (land, air,
 * soldier, ..., the object, the top bits). 1 */
int32_t __cdecl IsoDisplayObstructInfoC(uint8_t *iso, int32_t x, uint32_t y)
{
    g_iso = iso;
    IsoPauseGame(iso, 1, 1);
    int a, b;
    int32_t at = IsoTilePosC(iso, &x, &y, &a, &b);
    uint32_t c = I(uint32_t *, 0x1934)[(y << (I(uint8_t, 0x1aa0) & 0x1f)) + x];
    static char title[0x80], text[0x800];
    wsprintfA(title, S(0x1013f05c), x, y, at);
    wsprintfA(text, S(0x1013f08c), c & 1, c >> 1 & 1, c >> 2 & 1, c >> 3 & 1, c >> 4 & 0xf, c >> 8 & 0xf, c >> 12 & 1, c >> 13 & 1,
              c >> 14 & 1, c >> 15 & 1, c >> 16 & 0xfff, c >> 28 & 1, c >> 29 & 1, c >> 30 & 1, c >> 31);
    dev_box(iso, text, title);
    return 1;
}

#define fn_100d2552 ORIG(void(__cdecl *)(uint16_t), 0x100d2552)

/* a unit set patrolling afresh (`patrol_order`), heading for its vector's point */
static void unit_repatrol(uint16_t id)
{
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
    patrol_order(id, 0xffff, 1, 1, 0, 0, 0, 1);
    if (P(int16_t, u, 0x11b) > 0) {
        uint8_t *v = I(uint8_t *, 0x1984) + P(int16_t, u, 0x11b) * 0x12;
        P(uint16_t, u, 0x70) = P(uint16_t, v, 4);
        P(uint16_t, u, 0x72) = P(uint16_t, v, 6);
    }
}

/* 0x10059849 (exported): a developer's command for the local player's selection: 0
 * 0x100d2552 for its first unit, 1 the first unit patrols afresh, 2 and 3 the same for
 * every selected unit. 0 without a first unit, else 1 */
int32_t __cdecl IsoSendUnitCommandC(uint8_t *iso, uint32_t cmd)
{
    g_iso = iso;
    int32_t me = I(int32_t, 0x1b65);
    uint16_t first = *I(uint16_t *, 0x193c + me * 4);
    if (!first || !I(uint8_t **, ISO_UNITS)[first])
        return 0;
    switch (cmd) {
    case 0:
        fn_100d2552(first);
        break;
    case 1:
        unit_repatrol(first);
        break;
    case 2:
    case 3:
        for (int32_t i = 0; i < I(int32_t, 0x1b23 + me * 4); i++) {
            uint16_t id = I(uint16_t *, 0x193c + me * 4)[i];
            if (!id || !I(uint8_t **, ISO_UNITS)[id])
                continue;
            if (cmd == 2)
                fn_100d2552(id);
            else
                unit_repatrol(id);
        }
        break;
    }
    return 1;
}
