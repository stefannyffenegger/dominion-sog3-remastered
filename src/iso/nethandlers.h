/* Game logic: receivers of network messages (nethandlers.c) */
#ifndef DOMINION_ISO_NETHANDLERS_H
#define DOMINION_ISO_NETHANDLERS_H

#include <stdint.h>

uint32_t __cdecl net_in_bbe(uint8_t *iso, int32_t from, const uint32_t *m);
uint32_t __cdecl net_in_c26(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_speed(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_wall(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_c3d(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_main_plant(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_c5f(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_c42(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_c43(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_send_c48(uint8_t *iso, int32_t from);
uint32_t __cdecl net_in_change_player(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_object_kill(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_object_kill(uint16_t k, uint8_t how);
uint32_t __cdecl net_in_c59(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_c5e(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_command(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_send_halt(uint16_t id);
uint32_t __cdecl net_in_halt(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_build(uint8_t *iso, int32_t from, uint8_t *m);
uint32_t __cdecl net_in_ally_offer(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_c56(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_c2d(int32_t from, uint8_t *m);
uint32_t __cdecl net_in_c40(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_leave_host(uint8_t *iso, int32_t from, uint8_t *m);
uint32_t __cdecl net_in_leave(uint8_t *iso, int32_t from, const uint8_t *m);
void __cdecl allies_stop_attacking(uint8_t p, uint8_t ally);
void __cdecl IsoToggleAlliedC(uint8_t *iso, int32_t reply);
uint32_t __cdecl net_in_ally_break(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_ally_accept(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_c4e(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_resources(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_player_out(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_cheat(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_defeat(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_path_point(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_in_waiting(uint8_t *iso, int32_t from, const uint8_t *m);

#endif
