/* Multiplayer: the session's messages to their handlers (netreceive.c) */
#ifndef DOMINION_ISO_NETRECEIVE_H
#define DOMINION_ISO_NETRECEIVE_H

#include <stdint.h>

uint32_t __stdcall IsoReceiveSysMsg(uint8_t *iso, int32_t from, int32_t type);
uint32_t __stdcall IsoReceiveMsg(uint8_t *iso, int32_t from, uint32_t type);
uint32_t __stdcall net_deliver(uint8_t *iso, int32_t from, uint32_t type, uint8_t *msg, uint32_t *done);
uint32_t __stdcall net_queue_receive(uint8_t *iso, int32_t from, int32_t system, uint32_t type, int16_t len);
uint32_t __stdcall IsoNetworkLoop(uint8_t *iso);

#endif
