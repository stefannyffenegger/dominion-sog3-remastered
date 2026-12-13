/* (ours) Single Player -> SKIRMISH: a game against computer players without the multiplayer
 * menus and without opening the network.
 *
 * A skirmish is a network game hosted alone (the computer players are added in the lobby),
 * so the entry walks the original's hosting menus for the player: Multi Player's
 * connection type (TCP/IP), the callsign (as last entered, else "Player"), CREATE and the
 * game name (as last entered, else "Skirmish"), and ends in the lobby. NETPLAY then creates the session without sockets
 * (RtTakeLocalSession), so nothing is opened to the network.
 *
 * The menus are the game script's (DOMINION.bin): array 0x13 holds a row of 34 cells per
 * menu: the next menu per button (cells 0-6), whether the button is on (7-13), panels
 * (14-17), the menu's own handlers (18, 33), a handler per button (19-25) and the label
 * sprite per button (26-32). Single Player (menu 1) has CAMPAIGN and MISSION in rows 1
 * and 2 and BACK in row 6; row 3 becomes SKIRMISH. Its label is a copy of MISSION's
 * sprite record whose bitmap, a copy of MISSION's entry, is drawn from the letters of the
 * MISSION, BACK and SEARCH labels. Everything is done only where the script's values are
 * the ones known.
 *
 * Row 4 becomes MAP MAKER (the map editor, docs/MAPEDITOR.md; no label has a D for EDITOR:
 * its letters come from CAMPAIGN, BACK and CREATE). It walks the same way into the lobby
 * with the editor's mode on (RtMapEditorMode, read by the game logic); as a match needs two
 * players, it adds a computer player and presses Go, and the player picks the map and
 * starts. */
#include <string.h>
#include "rtcore.h"
#include "rt.h"
#include "rt_obj.h"
#include "res.h"
#include "utils.h"
#include "platform.h"
#include "skirmish_menu.h"

typedef uint32_t U;

#define RU(off) R(U, off)
#define RT_GLOBALS 0x3f4f
#define VAR(n) RU(RT_GLOBALS + (n) * 4)
#define RES RP(ResFile *, RT_RES)
#define TYPE(id) ((U)ResGetType(RES, id))

#define MENU_TABLE 0x13    /* the menu array */
#define MENU_CELLS 34
#define MENU_SP 1          /* Single Player */
#define MENU_ROW 3         /* its free row */
#define MENU_CONNECT 5     /* Multi Player: the connection type */
#define MENU_SESSIONS 12   /* SEARCH / CREATE */
#define MENU_GAME_NAME 7
#define MENU_LOBBY 8
#define LABEL_CAMPAIGN 1010 /* sprite records; their bitmaps are the next ids */
#define LABEL_MISSION 1012
#define LABEL_BACK 1014
#define LABEL_SEARCH 1018
#define LABEL_CREATE 1020
#define TYPE_ARRAY 0xb    /* (a table resource) */
#define TYPE_SPRITE 0x14
#define TYPE_BITMAP 1
#define V_READY 0x6a5      /* the menu takes clicks */
#define V_MENU 0x6c2       /* the menu shown */
#define V_NET_READY 0x794  /* the connection is set up */
#define ACTION 0x7fff5a17u /* the rows' handlers: not script ids, caught in script_run */
#define ACTION_EDITOR 0x7fff5a18u
#define MENU_ROW_EDITOR 4

static struct {
    U sprite, bitmap;
} g_labels[2]; /* the labels' copies: SKIRMISH, MAP MAKER */
static int g_step, g_seen_busy, g_local, g_editor;
static uint32_t g_go_at;

/* ---- the label ---- */

/* a coded label's rows, top first: the segment type (0 clear, 1 shadow, 3 pixels) and the
 * pixel of each point; 0 if it is not a coded bitmap of at most w x h */
static int label_rows(ResFile *rf, U id, uint8_t *type, uint8_t *pix, int w, int h, int *bw, int *bh)
{
    uint32_t size = 0;
    uint8_t *bm = ResLoadResource(rf, id, &size);
    const ResDib *d = (const ResDib *)bm;
    int ok = 0;
    if (!bm || size < sizeof(ResDib) || !(d->flags & DIB_RLE) || d->width <= 0 || d->width > w || (int)d->height > h)
        goto done;
    const uint8_t *s = bm + sizeof(ResDib), *end = bm + size;
    *bw = d->width, *bh = (int)d->height;
    for (int r = 0; r < *bh; r++) {
        int y = *bh - 1 - r, x = 0; /* (rows are stored bottom first) */
        if (s + 2 > end)
            goto done;
        int n = s[0];
        s += 2;
        for (int k = 0; k < n; k++) {
            if (s + 2 > end)
                goto done;
            int v = s[0] | s[1] << 8, len = v & 0x7ff, t = v >> 11;
            s += 2;
            if (x + len > *bw || (t == 3 && s + len > end))
                goto done;
            for (int i = 0; i < len; i++) {
                type[y * w + x + i] = (uint8_t)(t == 3 ? 3 : t == 1 ? 1 : 0);
                pix[y * w + x + i] = t == 3 ? s[i] : 0;
            }
            if (t == 3)
                s += len + (len & 1);
            x += len;
        }
    }
    ok = 1;
done:
    if (bm)
        winfree(bm);
    return ok;
}

/* A label from letters of the original's labels: per letter a source label and its
 * columns (the letter with its shadow to its right; src -1: a gap of x0 blank columns),
 * coded as the labels are; NULL if the sources are not the ones known. A letter's
 * leading columns without a pixel of its own (a shadow of the letter before it in its
 * label) are cleared. */
typedef struct {
    int src, x0, x1;
} Letter;
typedef struct {
    U ids[3];       /* the source labels' bitmaps */
    int dims[3][2]; /* their sizes */
    const Letter *letters;
    int n;
} LabelSpec;

/* SKIRMISH: from MISSION, BACK and SEARCH */
static const Letter skirmish_letters[] = {
    {0, 24, 40}, {1, 45, 62}, {0, 19, 24}, {2, 49, 64}, /* S K I R */
    {0, 0, 19},  {0, 19, 24}, {0, 24, 40}, {2, 79, 95}, /* M I S H */
};
static const LabelSpec skirmish_label = {{LABEL_MISSION + 1, LABEL_BACK + 1, LABEL_SEARCH + 1},
                                         {{94, 19}, {62, 18}, {95, 19}},
                                         skirmish_letters,
                                         8};
/* MAP MAKER: from CAMPAIGN, BACK and CREATE (no label has a D for EDITOR) */
static const Letter maker_letters[] = {
    {0, 31, 49}, {0, 14, 31}, {0, 49, 64}, {-1, 6, 0},                 /* M A P _ */
    {0, 31, 49}, {0, 14, 31}, {1, 45, 62}, {2, 72, 88}, {2, 14, 28}, /* M A K E R */
};
static const LabelSpec maker_label = {{LABEL_CAMPAIGN + 1, LABEL_BACK + 1, LABEL_CREATE + 1},
                                      {{117, 19}, {62, 18}, {88, 18}},
                                      maker_letters,
                                      9};

static uint8_t *label_make(ResFile *rf, const uint8_t *model, uint32_t *size, const LabelSpec *spec)
{
    enum { W = 128, H = 24, OW = 160 };
    static uint8_t type[3][W * H], pix[3][W * H], ot[OW * H], op[OW * H];
    int oh = 0, x = 0;
    for (int i = 0; i < 3; i++) {
        int bw, bh;
        memset(type[i], 0, sizeof type[i]);
        if (!label_rows(rf, spec->ids[i], type[i], pix[i], W, H, &bw, &bh) || bw != spec->dims[i][0] ||
            bh != spec->dims[i][1])
            return NULL;
        if (bh > oh)
            oh = bh;
    }
    memset(ot, 0, sizeof ot);
    memset(op, 0, sizeof op);
    for (int c = 0; c < spec->n; c++) {
        const Letter *l = &spec->letters[c];
        if (l->src < 0) {
            x += l->x0;
            continue;
        }
        int own = 0;
        for (int sx = l->x0; sx < l->x1 && x < OW; sx++, x++)
            for (int y = 0; y < oh; y++) {
                if (type[l->src][y * W + sx] == 3)
                    own = 1;
                if (!own) { /* (still the shadow of the letter before) */
                    int any = 0;
                    for (int yy = 0; yy < oh; yy++)
                        any |= type[l->src][yy * W + sx] == 3;
                    if (!any)
                        continue;
                    own = 1;
                }
                ot[y * OW + x] = type[l->src][y * W + sx];
                op[y * OW + x] = pix[l->src][y * W + sx];
            }
    }
    int ow = x;
    /* coded: per row (bottom first) the segment count, 2, then the segments */
    uint32_t n = sizeof(ResDib) + (uint32_t)oh * (2 + OW * 3);
    uint8_t *out = winmalloc(n, 1), *o;
    if (!out)
        return NULL;
    memcpy(out, model, sizeof(ResDib));
    ResDib *d = (ResDib *)out;
    d->width = ow;
    d->pitch = ((uint32_t)ow + 3) & ~3u;
    d->height = (uint32_t)oh;
    d->bits = PTR32_INIT(out + sizeof(ResDib));
    o = out + sizeof(ResDib);
    for (int y = oh - 1; y >= 0; y--) {
        uint8_t *count = o;
        const uint8_t *t = ot + y * OW, *p = op + y * OW;
        int segs = 0, last = ow;
        while (last > 0 && !t[last - 1])
            last--;
        o += 2;
        for (int a = 0; a < last;) {
            int b = a;
            while (b < last && t[b] == t[a])
                b++;
            uint16_t v = (uint16_t)((t[a] == 3 ? 3 : t[a]) << 11 | (b - a));
            o[0] = (uint8_t)v, o[1] = (uint8_t)(v >> 8);
            o += 2;
            if (t[a] == 3) {
                memcpy(o, p + a, (size_t)(b - a));
                o += (b - a) + ((b - a) & 1);
            }
            segs++;
            a = b;
        }
        count[0] = (uint8_t)segs, count[1] = 2;
    }
    if (size)
        *size = (uint32_t)(o - out);
    return out;
}

uint8_t *skirmish_menu_bitmap(ResFile *rf, uint32_t id, uint8_t *bm, uint32_t *size)
{
    const LabelSpec *spec = NULL;
    for (int i = 0; i < 2; i++)
        if (g_labels[i].bitmap && id == g_labels[i].bitmap)
            spec = i ? &maker_label : &skirmish_label;
    if (!spec || !bm || rf != RES)
        return bm;
    uint8_t *label = label_make(rf, bm, size, spec);
    if (!label)
        return bm;
    winfree(bm);
    return label;
}

/* ---- the menu row ---- */

static U *menu_cells(U menu)
{
    if (TYPE(MENU_TABLE) != TYPE_ARRAY)
        return NULL;
    U *a = (U *)(uintptr_t)obj_entry(MENU_TABLE)[0];
    if (!a || a[4] != 2 || a[5] != MENU_CELLS || a[6] != 1 || a[1] < (menu + 1) * MENU_CELLS * 4)
        return NULL;
    return (U *)(uintptr_t)a[0] + menu * MENU_CELLS;
}

/* the label's copies, made again when they were taken away with the scene's objects */
static int label_ready(int k)
{
    ResFile *rf = RES;
    U g_sprite = g_labels[k].sprite, g_bitmap = g_labels[k].bitmap;
    if (g_sprite && TYPE(g_sprite) == TYPE_SPRITE && g_bitmap && TYPE(g_bitmap) == TYPE_BITMAP) {
        uint8_t *rec = ResLoadResource(rf, g_sprite, NULL);
        if (rec && P(U, rec, 8) == 1 && P(U, rec, 0x26) == g_bitmap)
            return 1;
    }
    g_labels[k].sprite = g_labels[k].bitmap = 0;
    if (TYPE(LABEL_MISSION) != TYPE_SPRITE || TYPE(LABEL_MISSION + 1) != TYPE_BITMAP)
        return 0;
    uint8_t *mission = ResLoadResource(rf, LABEL_MISSION, NULL);
    if (!mission || P(U, mission, 8) != 1 || P(U, mission, 0x26) != LABEL_MISSION + 1)
        return 0;
    /* (copies of the records, not obj_copy: that loads MISSION's sprite, shown at once) */
    U bitmap = ResCopyResource(rf, LABEL_MISSION + 1), sprite = bitmap ? ResCopyResource(rf, LABEL_MISSION) : 0;
    uint8_t *rec = sprite ? ResLoadResource(rf, sprite, NULL) : NULL;
    if (!rec) {
        if (bitmap)
            ResDeleteResource(rf, bitmap);
        return 0;
    }
    P(U, rec, 0x26) = bitmap;
    g_labels[k].sprite = sprite, g_labels[k].bitmap = bitmap;
    return 1;
}

/* Single Player's row 3: SKIRMISH, to the connection menu */
static void menu_patch(void)
{
    static const int32_t sp[MENU_CELLS] = {-1, 2, 3, -1, -1, -1, 0, 0, 1, 1, 0, 0, 0, 1, -1, -1, -1,
                                           -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 1010, 1012, -1, -1, -1, 1014, 144};
    U *c = menu_cells(MENU_SP);
    if (!c)
        return;
    if (c[0x13 + MENU_ROW] == ACTION) { /* (patched: the labels' copies may have gone) */
        for (int k = 0; k < 2; k++) {
            int row = k ? MENU_ROW_EDITOR : MENU_ROW, ok = label_ready(k);
            c[7 + row] = (U)ok;
            c[0x1a + row] = ok ? g_labels[k].sprite : 0xffffffffu;
        }
        return;
    }
    for (int i = 0; i < MENU_CELLS; i++)
        if ((int32_t)c[i] != sp[i])
            return;
    U *mp = menu_cells(0);
    if (!mp || mp[1] != MENU_CONNECT || !label_ready(0))
        return;
    c[MENU_ROW] = MENU_CONNECT;
    c[7 + MENU_ROW] = 1;
    c[0x13 + MENU_ROW] = ACTION;
    c[0x1a + MENU_ROW] = g_labels[0].sprite;
    if (label_ready(1)) { /* MAP MAKER: the same walk, to the lobby in the editor's mode */
        c[MENU_ROW_EDITOR] = MENU_CONNECT;
        c[7 + MENU_ROW_EDITOR] = 1;
        c[0x13 + MENU_ROW_EDITOR] = ACTION_EDITOR;
        c[0x1a + MENU_ROW_EDITOR] = g_labels[1].sprite;
    }
}

/* ---- walking the hosting menus ---- */

static void post(uint32_t msg, uintptr_t wp, intptr_t lp)
{
    plat_msg_post(RP(PlatWindow, RT_HWND), msg, wp, lp);
}

static void click(int x, int y)
{
    intptr_t lp = (intptr_t)((uint32_t)y << 16 | (uint32_t)x);
    post(PLAT_WM_MOUSEMOVE, 0, lp);
    post(PLAT_WM_LBUTTONDOWN, 1 /* MK_LBUTTON */, lp);
    post(PLAT_WM_LBUTTONUP, 0, lp);
}

/* the field shows the name last entered (Dominion.ini); none yet: this one is typed */
static void type_if_unset(const char *key, const char *name)
{
    char buf[64];
    if (plat_ini_string("Dominion", key, "", buf, sizeof buf, "Dominion.ini"))
        return;
    for (const char *c = name; *c; c++)
        post(PLAT_WM_CHAR, (uint8_t)*c, 1);
}

static void press_return(void)
{
    post(PLAT_WM_KEYDOWN, 0x0d, 1 | 0x1c << 16);
    post(PLAT_WM_KEYUP, 0x0d, (intptr_t)(1u | 0x1cu << 16 | 3u << 30));
}

int skirmish_menu_action(uint32_t id)
{
    if (id != ACTION && id != ACTION_EDITOR)
        return 0;
    g_editor = id == ACTION_EDITOR;
    g_step = 1;
    g_seen_busy = 0;
    g_local = 0;
    return 1;
}

/* After each handler the scripts ran from the queue: the next step once the menu it
 * waits for takes clicks again. Anything else (BACK, a message) ends the walk. */
void skirmish_menu_after(void)
{
    menu_patch();
    if (g_editor && !g_step && VAR(V_READY) &&
        (VAR(V_MENU) == 0 || VAR(V_MENU) == MENU_SP || VAR(V_MENU) == MENU_CONNECT || VAR(V_MENU) == MENU_SESSIONS))
        g_editor = 0; /* (back in the menus: the editor is left) */
    if (g_local && VAR(V_MENU) != MENU_GAME_NAME)
        g_local = 0; /* (the session was not created) */
    if (!g_step)
        return;
    if (g_step == 6) { /* (Go a second after the computer player came) */
        if (VAR(V_MENU) != MENU_LOBBY)
            g_step = 0;
        else if ((int32_t)(plat_time_ms() - g_go_at) >= 0)
            click(86, 93), g_step = 0;
        return;
    }
    if (!VAR(V_READY)) {
        g_seen_busy = 1;
        return;
    }
    if (!g_seen_busy)
        return;
    g_seen_busy = 0;
    U menu = VAR(V_MENU);
    switch (g_step) {
    case 1: /* the connection types: TCP/IP */
        if (menu != MENU_CONNECT)
            break;
        click(260, 171);
        g_step = 2;
        return;
    case 2: /* its callsign */
        if (menu != MENU_CONNECT || !VAR(V_NET_READY))
            break;
        type_if_unset("CallSign", "Player");
        press_return();
        g_step = 3;
        return;
    case 3:
        if (menu != MENU_SESSIONS)
            break;
        click(320, 381); /* CREATE */
        g_step = 4;
        return;
    case 4: /* the game's name: then the lobby */
        if (menu != MENU_GAME_NAME)
            break;
        g_local = 1;
        type_if_unset("SessionName", g_editor ? "Map Maker" : "Skirmish");
        press_return();
        g_step = g_editor ? 5 : 0;
        return;
    case 5: /* the editor: a match needs two players; a computer player (it does nothing:
             * the editor stops time) and Go. The player picks the map and starts. */
        if (menu != MENU_LOBBY)
            break;
        click(130, 108);
        g_go_at = plat_time_ms() + 1000;
        g_step = 6;
        return;
    }
    g_step = 0;
}

/* NETPLAY, creating a session: whether it is the skirmish's (once) */
int __cdecl RtTakeLocalSession(void)
{
    int local = g_local;
    g_local = 0;
    return local;
}

/* the map editor's mode: chosen with MAP MAKER, until the main, Single Player or the
 * network menus show again */
int __cdecl RtMapEditorMode(void)
{
    return g_editor;
}
