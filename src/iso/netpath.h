/* Multiplayer: a local unit's path to the other players (netpath.c) */
#ifndef DOMINION_ISO_NETPATH_H
#define DOMINION_ISO_NETPATH_H

#include <stdint.h>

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
    int16_t next;       /* the index after those sent */
    uint8_t count;      /* waypoints in the path */
    uint8_t mode;       /* bits 10-11 of +0x10e */
} PathMsg;              /* 33 bytes */

typedef struct {
    uint32_t time;
    uint16_t id;
    WayPos at;
    int16_t next;
    uint16_t w10;
} WaypointMsg;          /* 15 bytes */

typedef struct {
    uint32_t tick;
    uint16_t id;
    WayPos at;
    uint16_t unset;     /* the original leaves these two bytes unset */
    int16_t next;
    uint8_t u7a, arg;
    uint16_t w10;
    uint8_t mode;
    uint32_t extra;
} WaypointAtMsg;        /* 24 bytes */
#pragma pack(pop)

uint32_t __cdecl net_send_path(uint32_t id);
uint32_t __cdecl net_send_waypoint(uint32_t id);
uint32_t __cdecl net_send_waypoint_at(uint32_t id, int32_t index, uint8_t arg, uint32_t extra);

#endif
