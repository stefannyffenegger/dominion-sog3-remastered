/* The game logic, 0x1003254c-0x10032e6f: in a network game, a local unit's path to the other
 * players. A path is a chain of 18-byte waypoint records (iso+0x1984, the next one's index at
 * +0xe); the unit's +0x113 is its first, +0x121 the next to send. */
#include "iso_core.h"
#include "netflags.h"
#include "netpath.h"

#define dp_send ORIG(uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t), 0x10112050)
#define unit_is_local ORIG(int(__cdecl *)(uint32_t), 0x10010a60)
#define WP(i) (I(uint8_t *, 0x1984) + (int32_t)(i) * 0x12)
#define NEXT_SENT(u) P(int16_t, u, 0x121)
#define MSG_PATH 0xc1d
#define MSG_WAYPOINT 0xc1e
#define MSG_WAYPOINT_AT 0xc1f

#pragma pack(push, 1)
typedef struct {
    uint16_t x, y;      /* +4, +6 */
    uint8_t kind;       /* +9 */
} WayPos;

typedef struct {
    uint32_t time;      /* the first waypoint's +0 */
    uint16_t id, x, y;  /* the unit's position */
    uint8_t facing;     /* +0x79 */
    WayPos first;
    uint16_t first_10;
    WayPos second;      /* with two waypoints or more (the original leaves it unset otherwise) */
    uint16_t second_10;
    uint16_t goal_x, goal_y; /* +0x70, +0x72 */
    uint16_t next;      /* the index after those sent */
    uint8_t count;      /* waypoints in the path */
    uint8_t mode;       /* bits 10-11 of +0x10e */
} PathMsg;              /* 33 bytes */

typedef struct {
    uint32_t time;
    uint16_t id;
    WayPos at;
    uint16_t next, w10;
} WaypointMsg;          /* 15 bytes */

typedef struct {
    uint32_t tick;
    uint16_t id;
    WayPos at;
    uint16_t unset;     /* the original leaves these two bytes unset */
    uint16_t next;
    uint8_t u7a, arg;
    uint16_t w10;
    uint8_t mode;
    uint32_t extra;
} WaypointAtMsg;        /* 24 bytes */
#pragma pack(pop)
_Static_assert(sizeof(PathMsg) == 0x21 && sizeof(WaypointMsg) == 0xf && sizeof(WaypointAtMsg) == 0x18, "message sizes");

static void way_pos(WayPos *p, const uint8_t *w)
{
    p->x = P(uint16_t, w, 4);
    p->y = P(uint16_t, w, 6);
    p->kind = P(uint8_t, w, 9);
}

/* 0x1003254c: the start of a path: the unit, its first one or two waypoints and the count */
uint32_t __cdecl net_send_path(uint32_t id)
{
    PathMsg m = {0};
    uint8_t *u;
    if (!I(int32_t, 0x175))
        return 1;
    u = iso_unit((int)id);
    if (!P(int16_t, u, 0x113))
        return 1;
    if (!unit_is_local(id))
        return 0;
    m.id = (uint16_t)id;
    m.x = P(uint16_t, u, U_X);
    m.y = P(uint16_t, u, U_Y);
    m.facing = P(uint8_t, u, 0x79);
    m.goal_x = P(uint16_t, u, 0x70);
    m.goal_y = P(uint16_t, u, 0x72);
    NEXT_SENT(u) = P(int16_t, u, 0x113);
    uint8_t *w = WP(NEXT_SENT(u));
    way_pos(&m.first, w);
    m.next = P(uint16_t, w, 0xe);
    m.time = P(uint32_t, w, 0);
    m.first_10 = P(uint16_t, w, 0x10);
    m.mode = (uint8_t)(P(uint32_t, u, 0x10e) >> 10 & 3);
    NEXT_SENT(u) = P(int16_t, w, 0xe);
    int count = 0;
    for (int32_t i = P(int16_t, u, 0x113); i > 0; i = P(int16_t, WP(i), 0xe))
        count++;
    if (count > 1) {
        w = WP(NEXT_SENT(u));
        way_pos(&m.second, w);
        m.second_10 = P(uint16_t, w, 0x10);
        m.next = P(uint16_t, w, 0xe);
        NEXT_SENT(u) = P(int16_t, w, 0xe);
    }
    m.count = (uint8_t)count;
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_PATH, &m, sizeof m);
}

/* 0x10032a32: the next waypoint of the path, with its time (or the tick it is due, now plus
 * the network delay) */
uint32_t __cdecl net_send_waypoint(uint32_t id)
{
    WaypointMsg m;
    uint8_t *u;
    if (!I(int32_t, 0x175))
        return 1;
    u = iso_unit((int)id);
    if (NEXT_SENT(u) < 1)
        return 1;
    if (!unit_is_local(id))
        return 0;
    uint8_t *w = WP(NEXT_SENT(u));
    m.id = (uint16_t)id;
    way_pos(&m.at, w);
    m.next = P(uint16_t, w, 0xe);
    m.time = P(uint32_t, w, 0) ? P(uint32_t, w, 0) : I(uint32_t, 0x17dd) + (uint32_t)net_delay();
    m.w10 = P(uint16_t, w, 0x10);
    NEXT_SENT(u) = P(int16_t, w, 0xe);
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_WAYPOINT, &m, sizeof m);
}

/* 0x10032cd4: one given waypoint of the unit's, with two more values */
uint32_t __cdecl net_send_waypoint_at(uint32_t id, int32_t index, uint8_t arg, uint32_t extra)
{
    WaypointAtMsg m = {0};
    if (!I(int32_t, 0x175))
        return 1;
    if (!unit_is_local(id))
        return 0;
    uint8_t *u = iso_unit((int)id);
    uint8_t *w = WP(index);
    m.tick = I(uint32_t, 0x17dd);
    m.id = (uint16_t)id;
    way_pos(&m.at, w);
    m.next = P(uint16_t, w, 0xe);
    m.u7a = P(uint8_t, u, 0x7a);
    m.arg = arg;
    m.w10 = P(uint16_t, w, 0x10);
    m.mode = (uint8_t)(P(uint32_t, u, 0x10e) >> 10 & 3);
    m.extra = extra;
    return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_WAYPOINT_AT, &m, sizeof m);
}
