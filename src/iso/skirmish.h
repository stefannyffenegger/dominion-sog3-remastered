/* Ours (Phase 2): skirmish, a match against computer players (skirmish.c) */
#ifndef DOMINION_ISO_SKIRMISH_H
#define DOMINION_ISO_SKIRMISH_H

#include <stdint.h>

void __cdecl skirmish_place_starts(void);
void __cdecl skirmish_ai_turn(int32_t p);
int32_t __cdecl skirmish_active(void); /* this game is a skirmish */
/* network game: the computer players the host added in the lobby, run by the host's game */
int32_t __cdecl skirmish_runs(int32_t player); /* (here: their units count as this game's) */
int32_t __cdecl skirmish_computers(void);      /* how many this game runs */
int32_t __cdecl skirmish_humans(void);         /* (host) the humans in the game, this one included */
int32_t __cdecl skirmish_net_ai(void);         /* this game runs any (the AI works in this network game) */
void __cdecl skirmish_starts_begin(void);
void __cdecl skirmish_start_begin(int32_t player); /* around a player's start kit */
void __cdecl skirmish_start_end(int32_t player);
void __cdecl skirmish_starts_done(void);
uint32_t __cdecl skirmish_state_size(void); /* (multiplayer saves) */
void __cdecl skirmish_state_get(void *out);
void __cdecl skirmish_state_set(const void *in);
void __cdecl skirmish_resume_begin(void);
void __cdecl skirmish_resume_end(uint8_t saved_computers);

#endif
