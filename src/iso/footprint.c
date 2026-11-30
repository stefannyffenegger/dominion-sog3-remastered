/* The game logic, 0x100ef91a-0x100f0c6a: a structure's footprint on the map cells, and
 * whether a structure can be built at a place. */
#include "iso_core.h"
#include "unitorder.h"
#include "lineofsight.h"
#include "footprint.h"
#include "aievent.h"
#include "intfwave.h"
#include "power.h"
#include "status.h"
#include "walls.h"
#include "wells.h"
#include "maptiles.h"
#include "screen.h"
#include "tilepos.h"
#include "trig.h"

#define FP_ROWS 9
#define FP_COLS 5
#define g_srand ORIG(void(__cdecl *)(uint32_t), 0x100f4d60)
#define g_rand ORIG(int(__cdecl *)(void), 0x100f4d80)
#define fn_100f34a5 ORIG(int32_t(__cdecl *)(uint32_t), 0x100f34a5)

/* the footprint table (+0x18f8): rows of 5 values for each footprint */
static int32_t fp_value(int32_t shape, int32_t row, int32_t col)
{
    uint8_t *t = I(uint8_t *, 0x18f8);
    int32_t width = P(int32_t, t, 0x30);
    return P(int32_t, P(uint8_t *, t, 0), P(int32_t, t, 0x2c) * width * shape * 4 + width * row * 4 + col * 4);
}

static int is_anchor_value(int32_t v)
{
    return v == 2 || v == 4 || v == 6 || v == 8;
}

/* a cell of the footprint is taken */
static void cell_place(uint32_t *cell, int32_t v, uint32_t id, int vx, uint32_t vy)
{
    if (v == 1 || v == 2) {
        *cell |= 1;
        *cell |= 2;
        if (v == 2)
            *cell |= 8;
    } else if (v == 5 || v == 6) {
        *cell = 0x1000;
    } else if (v == 3 || v == 4) {
        *cell = 0x2000;
    } else if (v >= 8 && v <= 0x1e && I(int32_t, 0x154)) {
        if ((*cell >> 14 & 1) || (*cell >> 15 & 1))
            wall_unlink_at(vx, vy);
        *cell = v > 0x14 ? 1 : 0;
    }
    if (v != 3 && v != 5)
        flags_set_field16(cell, (int16_t)id);
    if (I(uint8_t, 0xeeb) & 8)
        IsoSetTileSet(g_iso, 2, vx, (int)vy);
}

/* a cell of the footprint is given up, and may keep a burnt mark */
static void cell_remove(uint32_t *cell, uint8_t *u, uint32_t id, int32_t idx, int burn, uint8_t *marks, int vx,
                        uint32_t vy, int at_anchor, int next_to_anchor)
{
    if (burn && marks && (uint8_t)(g_rand() & 0x1f) < 0x14 && !marks[idx] &&
        !fn_100f34a5(I(uint32_t *, 0x1904)[idx] & 0x7fff))
        marks[idx] = (uint8_t)(g_rand() % 5 + 0x37);
    if (P(int32_t, P(uint8_t *, u, 0x32), 0x74) == 3) {
        *cell &= 0xffffefff;
        *cell &= 0xffffdfff;
        if ((*cell >> 16 & 0xfff) == (id & 0xffff) && !(*cell >> 14 & 1))
            flags_clear_field16(cell);
        *cell = 0;
        return;
    }
    *cell = 0;
    if (P(int32_t, u, 0x10) == 0x5c) {
        if (at_anchor)
            *cell = 0x20000001;
        else if (next_to_anchor)
            *cell = 0x40000001;
        return;
    }
    uint32_t at = (vy << (I(uint8_t, 0x1aa0) & 31)) + (uint32_t)vx;
    uint32_t kind = I(uint32_t *, 0x1904)[at] & 0x7fff;
    if (*I(int32_t **, 0xd755)[kind])
        I(uint32_t *, 0x1934)[at] |= 1;
}

/* 0x100ef91a: marks the footprint of structure `id` on the map cells (`place` 1) or frees it
 * (0), `burn` leaving burnt ground at random. The cells are found from its first anchor
 * value; the random numbers are seeded from the type, so the marks repeat */
int32_t __stdcall IsoUpdateFootprintC(uint8_t *iso, uint32_t id, int32_t place, int32_t burn)
{
    g_iso = iso;
    uint32_t *cells = I(uint32_t *, 0x1934);
    uint8_t *marks = P(uint8_t *, I(uint8_t *, 0x1960), 0x10);
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id];
    int32_t x = P(int16_t, u, 0x52), y = P(int16_t, u, 0x54);
    int32_t shape = P(int32_t, P(uint8_t *, u, 0x32), 0x88);
    int32_t off_y = 0, off_x = 0, anchor_row = 0, anchor_col = 0;
    g_srand((uint32_t)(P(int32_t, u, 0xc) + 0x64));
    for (int32_t r = 0; r < FP_ROWS; r++)
        for (int32_t c = 0; c < FP_COLS; c++)
            if (is_anchor_value(fp_value(shape, r, c))) {
                off_y = r << 4;
                off_x = (c << 6) + (r % 2 ? 0x20 : 0);
                anchor_row = r;
                anchor_col = c;
            }
    for (int32_t r = 0; r < FP_ROWS; r++)
        for (int32_t c = 0; c < FP_COLS; c++) {
            int32_t v = fp_value(shape, r, c);
            if (v <= 0)
                continue;
            int sx = (c << 6) + x + (r % 2 ? 0x20 : 0) - off_x;
            int sy = (r << 4) + y - off_y;
            int vx = sx;
            uint32_t vy = (uint32_t)sy;
            int32_t idx = IsoVTilePosC(iso, &vx, &vy, &sx, &sy);
            if (place == 1) {
                cell_place(&cells[idx], v, id, vx, vy);
            } else if (place == 0) {
                int at = r == anchor_row && c == anchor_col;
                int beside = (r == anchor_row - 1 || r == anchor_row + 1) && (c == anchor_col || c == anchor_col + 1);
                cell_remove(&cells[idx], u, id, idx, burn, marks, vx, vy, at, beside);
            }
        }
    if (I(uint8_t, 0xeeb) & 8)
        IsoRefreshScreen(iso);
    return 0;
}

#define FAIL G(uint8_t, 0x1017df58) /* why a placement failed */
#define LOCAL(player) (I(uint32_t, 0x1b65) == (player))
#define CELL(x, y) I(uint32_t *, 0x1934)[((uint32_t)(y) << (I(uint8_t, 0x1aa0) & 0x1f)) + (x)]

/* a refusal: the local player sees `msg` (after the beacon directions are hidden, with
 * `hide`), and when placing the reason is kept */
static int32_t refuse(uint8_t *iso, uint32_t player, int hide, uint32_t msg, int placing, uint8_t code)
{
    if (LOCAL(player)) {
        if (hide)
            IsoHideBeaconDirections(iso);
        status_text((const char *)ORIG_PTR(msg), 0);
    }
    if (placing)
        FAIL = code;
    return 0;
}

/* 0x100f00bf: whether structure `type` can be built at (x, y) for `player`, with the
 * reason in 0x1017df58 when `placing` and shown to the local player. With the build
 * cursor sprite (+0x182a) and +0x154: it is hidden (result -1) while +0x17d is set and
 * +0x174 bit 7 clear when not placing, else shown again when not placing.
 * The place and each footprint cell (+0x18f8 shape +0x197c +0x88, laid out from its
 * anchor cell) must be on the screen area (8, 9) and seen by the local player (10); a
 * taken cell refuses: an energy wall (bit 14) unless a wall piece (types 0x40-0x4f) on a
 * wall that the anchor stands on (bit 14 without 15) and the player owns (11), cells
 * without bits 29/30 (13), other structures than a refinery on bits 29/30 (12). With
 * `power` (and for type 0x50 only while +0x196 of the player is set), it must be in
 * power range (14; outside a network game the AI hears event 10), and when placing,
 * other than types 0x50 and 0x80, have power (15; the local player hears 0x4e). With
 * +0x154 a wall piece must not be too close to a tower (16); otherwise the beacon
 * directions are hidden. A refinery (0x5c) must stand on an energy well with its anchor
 * (17) that is ready (18: depleted or not yet matured). The 7th argument is not read. */
int32_t __stdcall IsoCheckFootprintC(uint8_t *iso, uint32_t type, int32_t x, uint32_t y, int32_t power,
                                     uint32_t player, int32_t unused, int32_t placing)
{
    (void)unused;
    g_iso = iso;
    if (I(int32_t, 0x154) && *I(int32_t *, 0x182a) != -1) {
        uint32_t res = *I(uint32_t *, 0x182a);
        if (I(uint8_t, 0x17d) && !placing && !(I(uint8_t, 0x174) >> 7 & 1)) {
            SpriteHide(I(void *, 0x181e), RtGetResource(I(void *, ISO_APP), res)[1], 1);
            return -1; /* (the original's reason 7 here is never stored: not placing) */
        }
        if (!placing) {
            uint8_t *spr = (uint8_t *)RtGetResource(I(void *, ISO_APP), res)[1];
            P(uint32_t, spr, 0xec) = 0;
            SpriteShow(I(void *, 0x181e), spr, P(uint32_t, spr, 0x74), 1);
        }
    }
    int32_t minx = 0x20 - I(int32_t, 0xd709), miny = 0x10 - I(int32_t, 0xd71e);
    int32_t maxx = I(int32_t, 0xd709) - 0x20, maxy = I(int32_t, 0xd71e) - 0x10;
    int32_t kind = (int32_t)(type & 0xfffffffc);
    uint8_t *tab = I(uint8_t *, 0x197c);
    int32_t shape = P(int32_t *, tab, 0)[P(int32_t, tab, 0x2c) * (int32_t)type + 0x22];
    int wall_piece = (int32_t)type >= 0x40 && (int32_t)type <= 0x4f;
    /* the anchor cell (the last of values 2, 4, 6, 8); the original leaves its row and
     * column unset without one */
    int32_t ax = 0, ay = 0, arow = 0, acol = 0, on_wall = 0, well = 0;
    for (int32_t r = 0; r < FP_ROWS; r++) {
        for (int32_t c = 0; c < FP_COLS; c++) {
            int32_t v = fp_value(shape, r, c);
            if (!is_anchor_value(v))
                continue;
            ay = r << 4;
            ax = (r & 1) ? c * 0x40 + 0x20 : c << 6;
            arow = r;
            acol = c;
            if (v == 2 && wall_piece) {
                int tx = x, a, b;
                uint32_t ty = y;
                IsoVTilePosC(iso, &tx, &ty, &a, &b);
                uint32_t cell = CELL(tx, ty);
                if ((cell >> 14 & 1) && !(cell >> 15 & 1))
                    on_wall = 1;
            }
        }
    }
    if (minx > x || maxx < x || miny > (int32_t)y || (int32_t)y > maxy)
        return refuse(iso, player, 1, 0x1015ba04, placing, 8);
    int px = x, a, b;
    uint32_t py = y;
    IsoVTilePosC(iso, &px, &py, &a, &b);
    int32_t reach;
    int rx = 0;
    uint32_t ry = 0;
    if (!power || G(int32_t, 0x10118030)) {
        reach = 1;
    } else {
        rx = px;
        ry = py;
        reach = power_reachable(&rx, &ry, (int16_t)type, (uint8_t)player);
    }
    for (int32_t r = 0; r < FP_ROWS; r++) {
        for (int32_t c = 0; c < FP_COLS; c++) {
            if (fp_value(shape, r, c) <= 0)
                continue;
            int32_t cy = r * 0x10 + (int32_t)y - ay;
            int32_t cx = ((r & 1) ? c * 0x40 + x + 0x20 : c * 0x40 + x) - ax;
            if (minx > cx || maxx < cx || miny > cy || cy > maxy)
                return refuse(iso, player, 1, 0x1015ba24, placing, 9);
            int tx = cx;
            uint32_t ty = (uint32_t)cy;
            int32_t idx = IsoVTilePosC(iso, &tx, &ty, &a, &b);
            if (LOCAL(player) && I(int32_t, 0x154) &&
                !((I(uint32_t *, 0x1904)[idx] >> 24) & (1u << (player & 0x1f)) & 0xff))
                return refuse(iso, player, 1, 0x1015ba44, placing, 10);
            uint32_t cell = CELL(tx, ty);
            if (!(cell & 1) && !(cell >> 1 & 1) && !(cell >> 3 & 1) && !(cell >> 16 & 0xfff) && !(cell >> 2 & 1) &&
                !(cell >> 12 & 1) && !(cell >> 13 & 1))
                continue;
            if (cell >> 14 & 1) {
                if (!(cell >> 16 & 0xfff) && wall_piece && on_wall && cell_wall_owner(tx, ty) == player)
                    continue;
                return refuse(iso, player, 1, 0x1015ba68, placing, 0xb);
            }
            if (!(cell >> 29 & 1) && !(cell >> 30 & 1))
                return refuse(iso, player, 1, 0x1015baac, placing, 0xd);
            if (kind != 0x5c)
                return refuse(iso, player, 1, 0x1015ba8c, placing, 0xc);
            if (r == arow && c == acol && (cell >> 29 & 1))
                well = 1;
        }
    }
    if (power && (kind != 0x50 || I(uint8_t, 0x182 + (kind >> 2) + player * 41) >= 1)) {
        if (!reach) {
            if (LOCAL(player)) {
                IsoHideBeaconDirections(iso);
                status_text((const char *)ORIG_PTR(0x1015bacc), 0);
            }
            if (!I(int32_t, 0x175))
                ai_event((int32_t)player, 10, 0, 0);
            if (placing)
                FAIL = 0xe;
            return 0;
        }
        if (placing && kind != 0x80 && kind != 0x50) {
            if (!G(int32_t, 0x10118030))
                reach = power_reach_x(rx, ry, (uint8_t)player, (int)type, 0, 1);
            if (!reach) {
                if (LOCAL(player)) {
                    status_text((const char *)ORIG_PTR(0x1015baec), 0);
                    player_announce(I(uint32_t, 0x1b65), 0x4e, 1);
                }
                FAIL = 0xf;
                return 0;
            }
        }
    }
    if (!I(int32_t, 0x154) || !wall_piece)
        IsoHideBeaconDirections(iso);
    else if (!beacon_directions(x, y, (uint16_t)player))
        return refuse(iso, player, 1, 0x1015bb10, placing, 0x10);
    if (kind == 0x5c) {
        if (!well)
            return refuse(iso, player, 0, 0x1015bb28, placing, 0x11);
        uint32_t state;
        if (IsoFindActiveEnergyWellC(g_iso, x, (int32_t)y, &state) >= 0 && state != 2) {
            if (LOCAL(player))
                status_text((const char *)ORIG_PTR(state == 3 ? 0x1015bb54 : 0x1015bb74), 0);
            if (placing)
                FAIL = 0x12;
            return 0;
        }
    }
    if (LOCAL(player))
        status_text(0, 0);
    return 1;
}

/* 0x100f40e2: the wall segment through cell (x, y) is removed: from the post next to it
 * (`wall_post_near`, its direction) to the post along the opposite way. Not reached by a
 * test. */
void __cdecl wall_unlink_at(int32_t x, uint32_t y)
{
    int16_t dir[2] = {0, 0};
    int16_t a = (int16_t)wall_post_near(x, y, dir);
    if (a <= 0)
        return;
    int16_t b = (int16_t)wall_post_along(x, y, (int16_t)((dir[0] - 4) & 7));
    if (b > 0)
        wall_unlink((uint16_t)a, (uint16_t)b);
}

/* 0x100f0c6c (IsoUnitCanEnter): whether a transpad (unit `id`) may set down: its footprint
 * (the type's +0x88 row of the footprint table +0x18f8: 9 rows of 5, odd rows offset by 32,
 * the corner cell, value 2/4/6/8, giving the offset) stays inside the map ("Transpad base
 * is obstructed" on the status line otherwise, and the beacon arrows hidden) and every cell
 * of it is free: not blocked, not taken by another unit, no wall, building, mark or
 * reservation bits (1, 2, 8-11, 12-14). Not reached by a test. */
int32_t __stdcall IsoUnitCanEnter(uint8_t *iso, uint32_t id)
{
    g_iso = iso;
    int32_t x0 = 0x20 - I(int32_t, 0xd709), y0 = 0x10 - I(int32_t, 0xd71e), x1 = I(int32_t, 0xd709) - 0x20, y1 = I(int32_t, 0xd71e) - 0x10;
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id & 0xffff];
    int32_t ux = P(int16_t, u, 0x52), uy = P(int16_t, u, 0x54);
    uint8_t *ft = I(uint8_t *, 0x197c);
    int32_t row = P(int32_t, P(uint8_t *, ft, 0), 0x88 + P(int32_t, u, 0xc) * P(int32_t, ft, 0x2c) * 4);
    uint8_t *fp = I(uint8_t *, 0x18f8);
#define FOOT(r, c) P(int32_t, P(uint8_t *, fp, 0), P(int32_t, fp, 0x30) * (r) * 4 + P(int32_t, fp, 0x2c) * P(int32_t, fp, 0x30) * row * 4 + (c) * 4)
    int32_t ox = 0, oy = 0;
    for (int32_t r = 0; r < 9; r++)
        for (int32_t c = 0; c < 5; c++) {
            int32_t v = FOOT(r, c);
            if (v == 2 || v == 4 || v == 6 || v == 8) {
                oy = r << 4;
                ox = (r % 2 == 0) ? c << 6 : c * 0x40 + 0x20;
            }
        }
    for (int32_t r = 0; r < 9; r++)
        for (int32_t c = 0; c < 5; c++) {
            if (FOOT(r, c) <= 0)
                continue;
            int x = ((r % 2 == 0) ? c * 0x40 + ux : c * 0x40 + ux + 0x20) - ox;
            int y = r * 0x10 + uy - oy;
            if (x < x0 || x1 < x || y < y0 || y1 < y) {
                IsoHideBeaconDirections(iso);
                status_text((const char *)ORIG_PTR(0x1015bb90), 0);
                return 0;
            }
            int sx, sy;
            IsoVTilePos(iso, &x, &y, &sx, &sy);
            uint32_t f = I(uint32_t *, 0x1934)[((uint32_t)y << (I(uint8_t, 0x1aa0) & 0x1f)) + x];
            uint32_t who = f >> 16 & 0xfff;
            if ((f & 1) || (f >> 1 & 1) || (who && who != (id & 0xffff)) || (f >> 8 & 0xf) || (f >> 2 & 1) ||
                (f >> 12 & 1) || (f >> 13 & 1) || (f >> 14 & 1))
                return 0;
        }
#undef FOOT
    return 1;
}

/* 0x100c6737 (a handler in one of the original's tables): a transpad that has set down
 * (state 'E') takes order 0x43; otherwise, when it may and has no state yet, it sets down
 * (action 0x11). 1, or 0 when it may not. Not reached by a test. */
int32_t __cdecl transpad_land(uint32_t id)
{
    uint8_t *u = I(uint8_t **, ISO_UNITS)[id & 0xffff];
    if (P(uint8_t, u, 0x147) == 'E') {
        unit_order(id, 0x43, 1, 0);
        return 1;
    }
    if (!IsoUnitCanEnter(g_iso, id) || P(uint8_t, I(uint8_t **, ISO_UNITS)[id & 0xffff], 0x147))
        return 0;
    unit_set_action(id, 0x11, 1, 0);
    return 1;
}
