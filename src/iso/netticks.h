/* Multiplayer: the host's heartbeat to the players (netticks.c) */
#ifndef DOMINION_ISO_NETTICKS_H
#define DOMINION_ISO_NETTICKS_H

#include <stdint.h>

/* the turn message, 27 bytes */
#pragma pack(push, 1)
typedef struct {
    uint32_t now;       /* the host's clock when it sent the turn */
    uint32_t since;
    uint8_t from;
    uint8_t wait_for;
    uint32_t ticks;
    uint32_t peer;      /* the receiver's last round trip, as the host measured it */
    uint32_t sent_at;   /* timeGetTime */
    uint16_t turn_len, rate;
    uint8_t flags;      /* 1 and 2 paused, 4 waiting, 8 starts waiting, 0x10 stops, 0x20 before the start,
                           0x40 the player waits, 0x80 the receiver has left */
} TickMsg;
#pragma pack(pop)

uint32_t __cdecl net_send_first_turn(void);
uint32_t __cdecl net_send_ticks(void);
int32_t __cdecl net_receive_ticks(uint8_t *iso, int32_t from, TickMsg *m);

#endif
