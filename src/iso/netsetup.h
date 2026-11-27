/* Multiplayer: small setup exports (netsetup.c) */
#ifndef DOMINION_ISO_NETSETUP_H
#define DOMINION_ISO_NETSETUP_H

#include <stdint.h>

void __stdcall IsoSetNetDelay(uint8_t *iso, uint32_t delay);
uint32_t __stdcall IsoInitNetProcess(uint8_t *iso, uint32_t arg);
void __stdcall IsoInitChat(uint8_t *iso, uint32_t windows, uint32_t value, uint32_t font);
void __stdcall IsoSetHostOptions(uint8_t *iso, uint32_t a, uint32_t b, uint32_t c);
void __stdcall IsoSendReadyToStart(uint8_t *iso);
void __stdcall IsoSetNetworkTimer(uint8_t *iso, int32_t timer, uint32_t value);

#endif
