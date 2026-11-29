/* Game logic: unit ids taken in advance, and a joining player's list of units (netids.c) */
#ifndef DOMINION_ISO_NETIDS_H
#define DOMINION_ISO_NETIDS_H

#include <stdint.h>

void __cdecl net_take_ids(uint16_t *ids, uint8_t *count, int32_t take);
uint32_t __cdecl net_send_unit_info(uint8_t *iso, int32_t to, uint32_t after);
uint32_t __cdecl net_unit_info_none(uint8_t *iso, int32_t to, uint32_t after);
uint32_t __cdecl net_send_units_done(uint8_t *iso, int32_t to);
uint32_t __cdecl net_in_unit_info(uint8_t *iso, int32_t from, const uint8_t *m);
void __cdecl net_in_units_done(uint8_t *iso, int32_t from, const uint32_t *m);

#endif
