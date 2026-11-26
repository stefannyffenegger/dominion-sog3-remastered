/* The game logic, 0x100352fd-0x10035def: in a network game, another player's unit path
 * arriving (the messages of netpath.c). The waypoints become path nodes (iso+0x1984, 18
 * bytes); a node whose successor is still to come leads to -2, the end of a path to -3. Structures (kinds
 * 0x40-0x9f), dead units and the local player's own units are left alone. */
#include "iso_core.h"
#include "netpathin.h"

#define unit_is_local ORIG(int(__cdecl *)(uint32_t), 0x10010a60)
#define vector_new ORIG(int32_t(__cdecl *)(uint32_t, uint32_t), 0x100e98de)
#define vector_link ORIG(void(__cdecl *)(int32_t, int32_t, int32_t), 0x100d4450)
#define dest_claim ORIG(int32_t(__cdecl *)(uint32_t, uint32_t, uint32_t, int32_t), 0x100be084)
#define unit_path_follow ORIG(void(__cdecl *)(uint32_t, int32_t, uint32_t), 0x100e9260)
#define path_replace ORIG(void(__cdecl *)(uint32_t, int32_t), 0x100eaa98)
#define path_stop ORIG(int32_t(__cdecl *)(uint32_t, int32_t), 0x100d4947)
#define vector_free ORIG(void(__cdecl *)(int32_t), 0x100e9bbc)
#define occ_lower ORIG(void(__cdecl *)(int32_t, int32_t), 0x10067214)
#define unit_order ORIG(void(__cdecl *)(uint32_t, uint32_t, int32_t, int32_t), 0x1009cc91)
#define action_counts ORIG(int32_t(__cdecl *)(uint32_t), 0x10010ab0)
#define unit_pose                                                                            \
    ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint8_t *, int32_t, uint8_t *, \
                             int32_t *),                                                     \
         0x100e4c70)
#define path_steps_to                                                                        \
    ORIG(int32_t(__cdecl *)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,   \
                            int32_t, const uint8_t *, int32_t, int16_t *, int32_t *),        \
         0x100e5c00)
#define path_step                                                                            \
    ORIG(int32_t(__cdecl *)(uint32_t, int32_t, int16_t *, int16_t *, int16_t *, int16_t *, int16_t *), 0x100e6328)
#define WP(i) (I(uint8_t *, 0x1984) + (int32_t)(i) * 0x12)
#define TURN(a, b) G(int8_t, 0x1015b620 + (a) * 8 + (b))

/* the unit a message names, or 0 when it is gone, dead, a structure or the local player's */
static uint8_t *remote_unit(uint16_t id)
{
    uint8_t *u = iso_unit(id);
    if (!u || (P(uint8_t, u, 0x112) >> 1 & 1))
        return 0;
    if (P(int32_t, u, 0xc) >= 0x40 && P(int32_t, u, 0xc) <= 0x9f)
        return 0;
    if (unit_is_local(id))
        return 0;
    return u;
}

static void put_way(uint8_t *w, const WayPos *p)
{
    P(uint16_t, w, 4) = p->x;
    P(uint16_t, w, 6) = p->y;
    P(uint8_t, w, 9) = p->kind;
}

/* the last node leads to `next` when the path ends there, else to -2 (more to come) */
static void link_rest(int32_t k, int16_t next)
{
    vector_link(k, next < 1 ? next : -2, 0);
}

/* 0x100352fd: the start of a path, its first one or two waypoints; it replaces the unit's
 * path (or becomes it) */
uint32_t __cdecl net_receive_path(uint8_t *iso, int32_t from, const PathMsg *m)
{
    (void)from;
    g_iso = iso;
    uint8_t *u = remote_unit(m->id);
    if (!u)
        return 0;
    P(uint16_t, u, 0x70) = m->goal_x;
    P(uint16_t, u, 0x72) = m->goal_y;
    P(uint32_t, u, 0x10e) = (P(uint32_t, u, 0x10e) & 0xfffff3ff) | (uint32_t)(m->mode & 3) << 10;
    dest_claim(m->id, (uint32_t)(int16_t)m->goal_x, (uint32_t)(int16_t)m->goal_y, 0);
    int32_t first = vector_new(P(uint8_t, u, 0x14), (uint8_t)P(int32_t, u, 0xc));
    if (first < 1)
        return 0;
    uint8_t *w = WP(first);
    P(int8_t, w, 8)++;
    put_way(w, &m->first);
    P(uint32_t, w, 0) = m->time;
    P(uint16_t, w, 0x10) = m->first_10;
    P(uint16_t, w, 0xa) |= 0x100;
    if (m->count < 2) {
        link_rest(first, m->next);
    } else {
        int32_t second = vector_new(P(uint8_t, u, 0x14), (uint8_t)P(int32_t, u, 0xc));
        if (second < 1) {
            link_rest(first, m->next);
        } else {
            uint8_t *s = WP(second);
            P(int8_t, s, 8)++;
            put_way(s, &m->second);
            P(uint16_t, s, 0x10) = m->second_10;
            P(uint16_t, s, 0xa) |= 0x100;
            vector_link(first, (int16_t)second, 0);
            link_rest(second, m->next);
            P(int8_t, WP(second), 8)--;
        }
    }
    P(int8_t, WP(first), 8)--;
    if (P(int16_t, u, 0x113) < 1)
        unit_path_follow(m->id, first, 1);
    else
        path_replace(m->id, first);
    P(uint32_t, u, 0x10e) &= ~0x8000u;
    return 1;
}

/* 0x10035a49: the next waypoint of a path, added at its end */
uint32_t __cdecl net_receive_waypoint(uint8_t *iso, int32_t from, const WaypointMsg *m)
{
    (void)from;
    g_iso = iso;
    uint8_t *u = remote_unit(m->id);
    if (!u)
        return 0;
    int32_t k = vector_new(P(uint8_t, u, 0x14), (uint8_t)P(int32_t, u, 0xc));
    if (k < 1)
        return 0;
    P(int8_t, WP(k), 8)++;
    int32_t last = P(int16_t, u, 0x113);
    if (last < 1)
        P(int16_t, u, 0x113) = (int16_t)k;
    else
        while (P(int16_t, WP(last), 0xe) > 0)
            last = P(int16_t, WP(last), 0xe);
    if (last > 0)
        vector_link(last, (int16_t)k, 0);
    uint8_t *w = WP(k);
    put_way(w, &m->at);
    P(uint16_t, w, 0xa) |= 0x100;
    P(uint32_t, w, 0) = m->time;
    P(uint16_t, w, 0x10) = m->w10;
    link_rest(k, m->next);
    return 1;
}

/* frees the nodes from `k` on; while +0xe113 is set each node's cell gives up `mark`,
 * unless the node's +0xa bit 9 */
static void free_from(int32_t k, int32_t mark)
{
    while (k > 0) {
        int32_t at = k;
        k = P(int16_t, WP(at), 0xe);
        if (I(int32_t, 0xe113)) {
            int x = P(int16_t, WP(at), 4), y = P(int16_t, WP(at), 6), sx, sy;
            int32_t cell = IsoVTilePos(g_iso, &x, &y, &sx, &sy);
            if (!(P(uint16_t, WP(at), 0xa) >> 9 & 1))
                occ_lower(cell, mark);
        }
        vector_free((uint16_t)at);
    }
}

/* 0x10035def: one node of a remote unit's path changed. Without `arg` the node with the
 * same +0x10 takes the new place and ends the path (nodes after it are freed; without such
 * a node the whole path goes); with `arg` the unit turns to `u7a` where it stands, its path
 * cut to its first node. When the unit's first node changed in place and it already faces
 * its way, its steps there are planned again */
uint32_t __cdecl net_receive_waypoint_at(uint8_t *iso, int32_t from, const WaypointAtMsg *m)
{
    (void)from;
    g_iso = iso;
    uint32_t id = m->id;
    uint8_t *u = remote_unit(m->id);
    if (!u || P(int16_t, u, 0x113) < 1)
        return 0;
    int replan = 0;
    P(uint32_t, u, 0x10e) = (P(uint32_t, u, 0x10e) & 0xfffff3ff) | (uint32_t)(m->mode & 3) << 10;
    dest_claim(id, (uint32_t)(int16_t)m->at.x, (uint32_t)(int16_t)m->at.y, 0);
    if (!m->arg) {
        int32_t k = P(int16_t, u, 0x113);
        while (k > 0 && P(int16_t, WP(k), 0x10) != (int16_t)m->w10)
            k = P(int16_t, WP(k), 0xe);
        if (k < 1) {
            free_from(P(int16_t, u, 0x113), 2);
            P(int16_t, u, 0x113) = 0;
            P(int16_t, u, 0x123) = 0;
            return 0;
        }
        if (P(int16_t, u, 0x113) == k) {
            P(uint16_t, u, 0x6c) = m->at.x;
            P(uint16_t, u, 0x6e) = m->at.y;
            if (P(int32_t, P(uint8_t *, u, 0x32), 0xb0)) {
                P(uint8_t, u, 0x7b) = m->at.kind;
                P(uint8_t, u, 0x7a) = P(uint8_t, u, 0x7b);
                P(uint8_t, u, 0x79) = P(uint8_t, u, 0x7a);
            }
        }
        uint8_t *w = WP(k);
        P(uint16_t, w, 4) = m->at.x;
        P(uint16_t, w, 6) = m->at.y;
        P(uint8_t, w, 9) = m->at.kind;
        if (P(int16_t, u, 0x113) == k && P(uint8_t, u, 0x79) == P(uint8_t, u, 0x7a) && m->next < 1)
            replan = 1;
        int32_t rest = P(int16_t, w, 0xe);
        vector_link(k, m->next < 1 ? m->next : -3, 0);
        free_from(rest, 1);
    } else {
        uint8_t dir = P(uint8_t, u, 0x79);
        if (!TURN(m->u7a, dir) && TURN(P(uint8_t, u, 0x7a), dir))
            unit_order(id, 1, 1, 0);
        if (TURN(m->u7a, P(uint8_t, u, 0x79)) && !TURN(P(uint8_t, u, 0x7a), P(uint8_t, u, 0x79))) {
            uint8_t out, flip;
            int32_t moving;
            uint32_t pose = unit_pose(id, (uint32_t)(int8_t)P(uint8_t, u, 0x147), (uint32_t)P(int16_t, u, 0x113),
                                      P(uint8_t, u, 0x79), P(uint8_t, u, 0x7a), &out, 1, &flip, &moving);
            unit_order(id, pose, 1, 0);
        }
        P(uint8_t, u, 0x7a) = m->u7a;
        P(uint32_t, u, 0x10e) |= 0x1000000;
        uint8_t *w = WP(P(int16_t, u, 0x113));
        P(uint16_t, w, 4) = P(uint16_t, u, U_X);
        P(uint16_t, w, 6) = P(uint16_t, u, U_Y);
        P(uint8_t, u, 0x7a) = m->u7a;
        P(uint8_t, w, 9) = P(uint8_t, u, 0x7a);
        P(uint16_t, w, 0xa) |= 0x10;
        P(uint16_t, w, 0xa) |= 0x20;
        path_stop(id, P(int16_t, u, 0x113));
        P(uint32_t, u, 0x10e) |= 0x1000000;
        P(int16_t, u, 0x123) = 0;
        vector_link(P(int16_t, u, 0x113), m->next < 1 ? -3 : -2, 0);
    }
    if (replan) {
        int32_t frames;
        P(int16_t, u, 0x123) = (int16_t)path_steps_to(
            id, (uint32_t)P(int16_t, u, U_X), (uint32_t)P(int16_t, u, U_Y), P(uint8_t, u, 0x79), P(uint8_t, u, 0x7a),
            P(uint8_t, u, 0x147), (uint32_t)P(int16_t, u, 0x113), P(uint8_t, u, 0x15a), P(uint8_t, u, 0x158),
            P(const uint8_t *, u, 0x163), P(int16_t, u, 0x123), (int16_t *)(u + 0x127), &frames);
        path_step(id, frames, (int16_t *)(u + 0x123), (int16_t *)(u + 0x127), (int16_t *)(u + 0x133),
                  (int16_t *)(u + 0x12b), (int16_t *)(u + 0x12f));
        if (P(int16_t, u, 0x123) < 1) {
            P(uint32_t, u, 0x10e) |= 0x2000;
            P(uint8_t, u, 0x158) = 0;
            P(uint8_t, u, 0x14d) = 0xff;
            P(uint8_t, u, 0x14e) = 0xff;
            uint8_t flip;
            int32_t moving;
            uint32_t pose = unit_pose(id, (uint32_t)(int8_t)P(uint8_t, u, 0x147), (uint32_t)-1, P(uint8_t, u, 0x79),
                                      P(uint8_t, u, 0x7a), u + 0x7b, 0, &flip, &moving);
            unit_order(id, pose, 0, 0);
            P(uint32_t, u, 0x10e) = (P(uint32_t, u, 0x10e) & 0xbfffffff) | (uint32_t)(moving & 1) << 30;
        } else if (action_counts(P(uint8_t, u, 0x147)) && --P(int16_t, u, 0x123) == 0) {
            P(uint32_t, u, 0x10e) |= 0x2000;
        }
    }
    return 1;
}
