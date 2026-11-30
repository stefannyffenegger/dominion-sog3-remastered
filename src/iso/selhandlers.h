/* Game logic: the selection modes' click handlers and the orders they give (selhandlers.c) */
#ifndef DOMINION_ISO_SELHANDLERS_H
#define DOMINION_ISO_SELHANDLERS_H

#include <stdint.h>

void __cdecl mode_ally_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg);
void __cdecl mode_patrol_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg);
void __cdecl mode_recon_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg);
void __cdecl mode_none_click(void);
void __cdecl mode_guard_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg);
void __cdecl mode_follow_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg);
void __cdecl mode_detonate_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg);
void __cdecl mode_digger_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg);
void __cdecl mode_rendezvous_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg);
void __cdecl mode_withdraw_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg);
void __cdecl mode_virus_click(uint32_t id, int32_t x, int32_t y, uint32_t a, uint32_t b, int32_t msg);
void __cdecl order_detonate_at(uint16_t target);
void __cdecl order_guard(uint32_t id, uint16_t follow, int32_t x, uint32_t y, uint16_t flag);
int32_t __cdecl object_at_screen(int32_t x, int32_t y);
void __cdecl unit_attack_detonate(uint32_t id, uint16_t target, int32_t voice);
void __cdecl selection_patrol(const int32_t *points, const int32_t *delays, int32_t count, int32_t mode);

void __cdecl digger_dig_to(uint32_t id, int32_t x, int32_t y, uint32_t unload);
void __cdecl unit_halt_action23(uint32_t id);

void __cdecl unit_convoy(uint32_t id, const int32_t *points, int32_t n);
void __stdcall IsoAutoKillUnitsC(uint8_t *iso);

#endif
