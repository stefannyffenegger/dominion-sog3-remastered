/* Game logic: small exported getters and setters (smallexp.c) */
#ifndef DOMINION_ISO_SMALLEXP_H
#define DOMINION_ISO_SMALLEXP_H

#include <stdint.h>
#include "wintypes.h"

uint32_t __cdecl IsoGetUnitTypeStringC(uint8_t *iso, int32_t type, uint32_t res);
int32_t __stdcall IsoRepairUnitC(uint8_t *iso, int32_t id, int32_t unused);
uint8_t __cdecl IsoGetTabsetC(uint8_t *iso);
uint8_t __stdcall IsoGetTabsetBuildCelC(uint8_t *iso, int32_t tab, int32_t slot);
uint8_t __stdcall IsoGetBuildInfoC(uint8_t *iso, uint32_t type, int32_t side);
uint32_t __stdcall IsoFogOfWarC(uint8_t *iso, uint32_t on);
uint32_t __stdcall IsoGetGameClockC(uint8_t *iso);
uint32_t __stdcall IsoGetVersionC(uint8_t *iso);
uint32_t __stdcall IsoGetScrollRateC(uint8_t *iso, uint32_t *x, uint32_t *y);

void *__cdecl IsoAPIGetUnitC(uint8_t *iso, uint16_t id);
int32_t __stdcall IsoFindObjectC(uint8_t *iso, LONG x, LONG y, uint32_t *info);
int32_t __stdcall IsoShowUnitsC(uint8_t *iso, int32_t show);

int32_t __stdcall IsoInitIntfFXTableC(uint8_t *iso, uint32_t res);
void __cdecl IsoInsureBuildLightsC(uint8_t *iso, int32_t tab, int32_t slot, uint32_t a, uint32_t b);
int32_t __stdcall IsoSetRecallMapViewC(uint8_t *iso, uint32_t k, int32_t store);

int32_t __stdcall IsoGotoCommandPointC(uint8_t *iso, uint32_t player, uint32_t k);
int32_t __stdcall IsoSendToCommandPointC(uint8_t *iso, uint32_t player, uint32_t k);

void __stdcall IsoSetCommandPointC(uint8_t *iso, uint32_t player, uint32_t k, int32_t x, int32_t y);
int32_t __stdcall IsoDeleteCommandPointC(uint8_t *iso, uint32_t player, uint32_t k);

uint16_t __cdecl main_plant_of(int32_t player);
int32_t __stdcall IsoAutoRetreatC(uint8_t *iso, uint32_t player);

void __cdecl IsoAPIGetEnergyWellInfoC(uint8_t *iso, int32_t set, uint32_t w, uint32_t *oil, uint32_t *total, uint32_t *interval);
uint32_t __cdecl IsoDeleteBridgeC(uint8_t *iso, uint16_t id);

int32_t __stdcall IsoColonySpaceAvailC(uint8_t *iso, uint32_t player, uint32_t type);
int32_t __cdecl IsoIntfPlacementC(uint8_t *iso, int32_t k, int32_t scan);

void __cdecl IsoIntfScanBuildQueueC(uint8_t *iso, uint32_t res, int32_t scan, uint32_t *out);
int32_t __cdecl IsoDisplayRefineryInfoC(uint8_t *iso);

void __cdecl IsoAPIGetMissionInfoC(uint8_t *iso, int32_t set, uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d,
                                   int32_t *t1908, uint32_t *e, int32_t *t1860, int32_t *s1, int32_t *s2, int32_t *s3,
                                   int32_t *s4, int32_t *s5, int32_t *s6, int32_t *s7, uint8_t *bytes, uint8_t *sides);

int32_t __cdecl IsoAPIGetUnitInfoC(uint8_t *iso, int32_t set, uint16_t id, uint32_t *type, uint16_t *x, uint16_t *y,
                                   uint8_t *group, uint8_t *player, uint8_t *facing, uint8_t *b0, uint8_t *level,
                                   uint8_t *f2b, uint8_t *b5, uint32_t *flag, uint16_t *pad, uint8_t *side);

void __stdcall AIAPIInitArnoldC(uint8_t *iso);

void __stdcall IsoDeInitPopupMenuC(uint8_t *iso);

#endif
