/* Multiplayer: round trips to the host, men and materials, a target cleared (netping.c) */
#ifndef DOMINION_ISO_NETPING_H
#define DOMINION_ISO_NETPING_H

#include <stdint.h>

#pragma pack(push, 1)
typedef struct {
    uint32_t time;      /* timeGetTime when sent */
    uint8_t player;
    uint32_t longest;   /* the sender's longest trip since its last ping */
} PingMsg;              /* 9 bytes */

typedef struct {
    uint32_t time, men, materials;
} ResourcesMsg;         /* 12 bytes */

typedef struct {
    uint32_t time;
    uint16_t id;
    uint8_t unset[4];
} ClearTargetMsg;       /* 10 bytes */
#pragma pack(pop)

uint32_t __cdecl net_send_ping(void);
uint32_t __cdecl net_receive_ping(uint32_t unused, int32_t from, const PingMsg *m);
int __cdecl net_send_resources(void);
uint32_t __cdecl net_receive_resources(uint32_t unused, int32_t from, const ResourcesMsg *m);
uint32_t __cdecl net_send_clear_target(uint16_t id);
uint32_t __cdecl net_receive_clear_target(uint32_t unused, int32_t from, const ClearTargetMsg *m);

#endif
