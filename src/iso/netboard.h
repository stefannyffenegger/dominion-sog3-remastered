/* Multiplayer: a unit boarding or entering another (netboard.c) */
#ifndef DOMINION_ISO_NETBOARD_H
#define DOMINION_ISO_NETBOARD_H

#include <stdint.h>

#pragma pack(push, 1)
typedef struct {
    uint32_t time;
    uint16_t id, target;
    uint8_t arg;        /* passed on to 0x100b9c83 */
    uint8_t bit12;      /* the unit's +0x3e bit 12 */
    uint8_t arg2;
    uint8_t ok;         /* the host's answer: whether it worked (left unset by the request) */
} BoardMsg;             /* 12 bytes */
#pragma pack(pop)

uint32_t __cdecl net_send_board(uint32_t id, uint16_t target, uint8_t arg, uint8_t arg2);
uint32_t __cdecl net_receive_board_request(uint8_t *iso, int32_t from, BoardMsg *m);
uint32_t __cdecl net_receive_board(uint8_t *iso, int32_t from, const BoardMsg *m);

#endif
