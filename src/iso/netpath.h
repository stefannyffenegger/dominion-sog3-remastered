/* Multiplayer: a local unit's path to the other players (netpath.c) */
#ifndef DOMINION_ISO_NETPATH_H
#define DOMINION_ISO_NETPATH_H

#include <stdint.h>

uint32_t __cdecl net_send_path(uint32_t id);
uint32_t __cdecl net_send_waypoint(uint32_t id);
uint32_t __cdecl net_send_waypoint_at(uint32_t id, int32_t index, uint8_t arg, uint32_t extra);

#endif
