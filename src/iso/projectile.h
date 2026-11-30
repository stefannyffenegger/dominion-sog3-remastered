/* Game logic: projectiles (projectile.c) */
#ifndef DOMINION_ISO_PROJECTILE_H
#define DOMINION_ISO_PROJECTILE_H

#include <stdint.h>

int32_t __cdecl projectile_launch(uint32_t id, uint32_t unit, uint32_t x, uint32_t y, uint32_t target,
                                  uint32_t weapon);
int32_t __cdecl projectile_fly(uint32_t id, int32_t trail);
void __cdecl projectile_explode(uint32_t id);
void __cdecl projectile_explode_report(uint32_t id);
int32_t __cdecl projectile_beam_step(uint32_t id);
int32_t __cdecl projectile_launch_beam(uint32_t id, uint32_t unit, uint32_t x, uint32_t y, uint32_t target,
                                       uint32_t weapon);

void __cdecl handler_none(void);
int32_t __cdecl effect_spawn(uint32_t unit, uint32_t target, uint32_t x, uint32_t y, uint32_t weapon);
void __cdecl unit_vanish(uint32_t id);

int32_t __cdecl homing_arrive(uint32_t id);
int32_t __cdecl homing_timeout(uint32_t id);
void __cdecl homing_follow(uint8_t *e);
void __cdecl homing_steer(uint8_t *e);
void __cdecl homing_trail(uint8_t *e);
int32_t __cdecl homing_fly(uint32_t id, int32_t trail);

int32_t __cdecl projectile_launch_arc(uint32_t id, uint16_t unit, int16_t x, int16_t y, uint16_t target, int16_t weapon);

int32_t __cdecl arc_fly(uint32_t id);
void __cdecl arc_land(uint32_t id);

#endif
