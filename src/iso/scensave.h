/* Game logic: saving a scenario (scensave.c) */
#ifndef DOMINION_ISO_SCENSAVE_H
#define DOMINION_ISO_SCENSAVE_H

#include <stdint.h>

int32_t __stdcall IsoSaveScenarioC(uint8_t *iso, uint32_t name_id, uint32_t title_id, int32_t players,
                                   const int32_t *races, int32_t unused, int32_t is_wxm);
int32_t scenario_save(const char *path, const char *title, int32_t players, const int32_t *races, int32_t is_wxm);

#endif
