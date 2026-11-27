/* Multiplayer: the interface's build and sell requests (netrequest.c) */
#ifndef DOMINION_ISO_NETREQUEST_H
#define DOMINION_ISO_NETREQUEST_H

#include <stdint.h>

uint32_t __stdcall IsoSendWXPInfoChange(uint8_t *iso, uint32_t to, int32_t index);
uint32_t __stdcall IsoRequestAddUnit(uint8_t *iso, uint32_t player, uint8_t kind, uint8_t a4, uint32_t x,
                                     uint32_t y, uint32_t a7, uint8_t level, uint32_t asked, uint32_t flags);
int __cdecl net_sale_pending(uint32_t id);
uint32_t __stdcall IsoSendSellUnitRequest(uint8_t *iso, uint32_t id);
uint32_t __stdcall mark_for_sale(uint8_t *iso, uint32_t id);

#endif
