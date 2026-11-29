/* Game logic: small network exports (netexports.c) */
#ifndef DOMINION_ISO_NETEXPORTS_H
#define DOMINION_ISO_NETEXPORTS_H

#include <stdint.h>

void __stdcall IsoLoadHostIniSettingsC(uint8_t *iso);
void __stdcall IsoSendHostIniSettingsC(uint8_t *iso);
uint32_t __stdcall IsoRequestAllC(uint8_t *iso, uint32_t handler);
int32_t __stdcall IsoSetClockDelayC(uint8_t *iso);
int32_t __stdcall IsoRequestHostStatsC(uint8_t *iso, int32_t unused);
void __stdcall IsoKaboomC(uint8_t *iso);
int32_t __stdcall IsoPlayerIsDeadC(uint8_t *iso);
uint32_t __cdecl net_send_host_stats(uint8_t *iso);
uint32_t __cdecl net_in_host_stats(uint8_t *iso, int32_t from, const uint8_t *m);
uint32_t __cdecl net_send_player_out(uint8_t player, uint8_t a, uint8_t b);
void __stdcall IsoStopNetProcessC(uint8_t *iso);
void __stdcall IsoSendChatC(uint8_t *iso, int32_t allies, uint32_t text_id);
void __stdcall IsoNetWindowC(uint8_t *iso, int32_t how, int32_t player, int32_t seconds);
void __stdcall IsoActivateNetPlayerInfoWindowC(uint8_t *iso);
void __cdecl net_info_draw(int32_t full);
void __stdcall IsoResetElapsedClockC(uint8_t *iso);
void __stdcall IsoTaskSwitchC(uint8_t *iso, uint32_t away);

#endif
