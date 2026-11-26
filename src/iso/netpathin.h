/* Multiplayer: another player's unit path arriving (netpathin.c) */
#ifndef DOMINION_ISO_NETPATHIN_H
#define DOMINION_ISO_NETPATHIN_H

#include <stdint.h>
#include "netpath.h"

uint32_t __cdecl net_receive_path(uint8_t *iso, int32_t from, const PathMsg *m);
uint32_t __cdecl net_receive_waypoint(uint8_t *iso, int32_t from, const WaypointMsg *m);
uint32_t __cdecl net_receive_waypoint_at(uint8_t *iso, int32_t from, const WaypointAtMsg *m);

#endif
