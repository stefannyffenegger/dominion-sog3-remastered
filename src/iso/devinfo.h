/* Game logic: the developers' information boxes (devinfo.c) */
#ifndef DOMINION_ISO_DEVINFO_H
#define DOMINION_ISO_DEVINFO_H

#include <stdint.h>

const char *__cdecl unit_flag_name(uint32_t id, uint8_t which);
int32_t __cdecl IsoShowSelectedUnitInfoC(uint8_t *iso);
void __cdecl IsoShowComputerPlayerInfoC(uint8_t *iso);
void __cdecl IsoShowAllMenMaterialC(uint8_t *iso);
void __cdecl IsoShowAllPlayerInfoC(uint8_t *iso);
int32_t __cdecl IsoShiftChars(uint8_t *iso, uint32_t str_id, int32_t width, uint32_t a, uint32_t b, int32_t extra, char c,
                              uint32_t *len);
int32_t __cdecl IsoSetFollowUnitC(uint8_t *iso, int32_t on);
void __cdecl IsoEnableCaptureModeC(uint8_t *iso, int32_t on, uint32_t set);
void __cdecl IsoCaptureScreenC(uint8_t *iso);
int32_t __cdecl IsoGetPlayerInfoC(uint8_t *iso, int32_t p, uint32_t what, uint32_t str_id);
int32_t __cdecl IsoShowSelectedSectorInfoC(uint8_t *iso);
int32_t __cdecl IsoParseSessionNameC(uint8_t *iso, uint32_t full_id, uint32_t first_id);
void __cdecl IsoDisplayMapInfoC(uint8_t *iso);
void __cdecl IsoDisplaySpriteUsageC(uint8_t *iso);
void __cdecl IsoSetSpriteColorMapC(uint8_t *iso, uint32_t res, int32_t map);
int32_t __cdecl IsoDisplayObstructInfoC(uint8_t *iso, int32_t x, uint32_t y);
int32_t __cdecl IsoSendUnitCommandC(uint8_t *iso, uint32_t cmd);

#endif
