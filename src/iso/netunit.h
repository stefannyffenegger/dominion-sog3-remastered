/* Multiplayer: telling the other players about a new unit (netunit.c) */
#ifndef DOMINION_ISO_NETUNIT_H
#define DOMINION_ISO_NETUNIT_H

#include <stdint.h>

uint32_t __cdecl net_send_new_unit(uint32_t id);

#endif
