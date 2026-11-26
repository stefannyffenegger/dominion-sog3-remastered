/* Multiplayer: a remote unit turning, units built over the network (netunitin.c) */
#ifndef DOMINION_ISO_NETUNITIN_H
#define DOMINION_ISO_NETUNITIN_H

#include <stdint.h>

#pragma pack(push, 1)
typedef struct {
    uint32_t serial;    /* the unit's +0x149 */
    uint16_t id, x, y;
    uint8_t u7a, dir;
} FaceInMsg;            /* 12 bytes, as net_send_face sends it */

typedef struct {
    uint32_t time;
    uint32_t asked;     /* nonzero: the requester shows the build error */
    uint32_t player;
    uint16_t id;
    uint8_t kind, a4;
    uint16_t x, y;
    uint8_t a7;
    uint16_t player_next; /* iso+0xd6cb, per player */
    uint8_t level;
    uint32_t flags;
} BuildRequestMsg;      /* 28 bytes, the layout of net_send_new_unit */

typedef struct {
    uint32_t time, asked, player;
    uint8_t kind, error;
} BuildAnswerMsg;       /* 14 bytes */
#pragma pack(pop)

uint32_t __cdecl net_receive_face(uint8_t *iso, int32_t from, const FaceInMsg *m);
uint32_t __cdecl net_receive_build_request(uint8_t *iso, int32_t from, BuildRequestMsg *m);
uint32_t __cdecl net_receive_build_answer(uint8_t *iso, int32_t from, const BuildAnswerMsg *m);
uint32_t __cdecl net_receive_new_unit(uint8_t *iso, int32_t from, const BuildRequestMsg *m);

#endif
