/* Multiplayer: telling the other players about a unit's upgrade (netupgrade.c) */
#ifndef DOMINION_ISO_NETUPGRADE_H
#define DOMINION_ISO_NETUPGRADE_H

#include <stdint.h>

uint32_t __cdecl net_send_upgrade(uint32_t id);

#endif
