/* The game logic, 0x100e2095-0x100e24f7: the computer player's three record tables. */
#include "iso_core.h"
#include "aidata.h"
#include "groups.h"
#include "aislots.h"
#include "aitables.h"
#include "targets.h"
#include "squadlist.h"
#include "aitasks.h"
#include "imports.h"
#include "platform.h"

#define AI GP(uint8_t *, 0x1018b604)
#define AI_SET(v_) GP_SET(uint8_t *, 0x1018b604, v_)
#define TABLE_A GP(uint8_t *, 0x1018b610)
#define TABLE_A_SET(v_) GP_SET(uint8_t *, 0x1018b610, v_)
#define TABLE_B GP(uint8_t *, 0x1018b608)
#define TABLE_B_SET(v_) GP_SET(uint8_t *, 0x1018b608, v_)
#define TABLE_C GP(uint8_t *, 0x1018b600)
#define TABLE_C_SET(v_) GP_SET(uint8_t *, 0x1018b600, v_)
#define COUNT 2000
#define orig_malloc ((uint8_t *(__stdcall *)(uint32_t, int32_t))imp_winmalloc)

/* 0x100e2095: allocates the AI's unit (0x120 bytes), squad (0x130) and task (0x74) records,
 * 2000 of each, as free lists, then its other records. 0 on failure.
 * original: after allocating table B it tests table A again, so a failed B is not caught. */
int32_t __cdecl ai_tables_init(void)
{
    TABLE_A_SET(orig_malloc(0x8ca00, 1));
    if (!TABLE_A)
        return 0;
    for (int32_t i = 0; i < COUNT; i++) {
        uint8_t *r = TABLE_A + i * 0x120;
        P(int32_t, r, 0) = 0;
        P(int32_t, r, 8) = i - 1;
        P(int32_t, r, 4) = i + 1;
        P(int32_t, r, 0x18) = -1;
        P(int32_t, r, 0x110) = -1;
        P(int32_t, r, 0x114) = -1;
        P(int32_t, r, 0x118) = -1;
        P(int32_t, r, 0x11c) = -1;
        P(int32_t, r, 0x2c) = -1;
        P(int32_t, r, 0x28) = -1;
        P(int32_t, r, 0x20) = 0;
    }
    P(int32_t, TABLE_A + (COUNT - 1) * 0x120, 4) = -1;
    ai_set_head(0);

    TABLE_B_SET(orig_malloc(0x94700, 1));
    if (!TABLE_A)
        return 0;
    for (int32_t i = 0; i < COUNT; i++) {
        uint8_t *r = TABLE_B + i * 0x130;
        P(int32_t, r, 0) = 0;
        P(int32_t, r, 8) = i - 1;
        P(int32_t, r, 4) = i + 1;
        P(int32_t, r, 0x24) = -1;
        P(int32_t, r, 0x28) = -1;
        P(int16_t, r, 0x34) = 0;
        P(int32_t, r, 0x114) = 0;
        P(int32_t, r, 0xe0) = 0;
        P(int32_t, r, 0xe4) = 0;
        P(int32_t, r, 0xe8) = 0;
        P(int32_t, r, 0xec) = 0;
    }
    P(int32_t, TABLE_B + (COUNT - 1) * 0x130, 4) = -1;
    squad_set_first(0);

    TABLE_C_SET(orig_malloc(0x38a40, 1));
    if (!TABLE_C)
        return 0;
    for (int32_t i = 0; i < COUNT; i++) {
        uint8_t *r = TABLE_C + i * 0x74;
        P(int32_t, r, 0) = 0;
        P(int32_t, r, 0x18) = i - 1;
        P(int32_t, r, 0x14) = i + 1;
    }
    P(int32_t, TABLE_C + (COUNT - 1) * 0x74, 0x14) = -1;
    task_set_free_head(0);
    if (!ai_records_init())
        return 0;
    return records_1017c888_alloc(P(uint32_t, AI, 0xa3c)) != 0;
}

/* 0x100e24f7: the AI's tables freed: targets, tasks, squads (their pointers kept, as the
 * original), the AI records, the group records and the players (cleared). Not reached by a
 * test. */
void __cdecl ai_tables_free(void)
{
    if (GP(void *, 0x1018b610))
        winfree(GP(void *, 0x1018b610));
    if (GP(void *, 0x1018b600))
        winfree(GP(void *, 0x1018b600));
    if (GP(void *, 0x1018b608))
        winfree(GP(void *, 0x1018b608));
    ai_records_free();
    groups_free();
    if (GP(void *, 0x1018b604)) {
        winfree(GP(void *, 0x1018b604));
        GP_SET(void *, 0x1018b604, 0);
    }
}

/* 0x100e315a: the same (a wrapper). Not reached by a test. */
void __cdecl ai_shutdown(void) { ai_tables_free(); }

/* 0x100e25d5: the AI's data written to a saved game (players 0xa4c bytes, targets
 * 0x8ca00, tasks 0x38a40, squads 0x94700, then the records and groups): 0 at the first
 * failure. Not reached by a test. */
int32_t __cdecl ai_data_write(int32_t f)
{
    PlatMmio h = (PlatMmio)(uintptr_t)f;
    return plat_mmio_write(h, GP(char *, 0x1018b604), 0xa4c) >= 1 && plat_mmio_write(h, GP(char *, 0x1018b610), 0x8ca00) >= 1 &&
           plat_mmio_write(h, GP(char *, 0x1018b600), 0x38a40) >= 1 && plat_mmio_write(h, GP(char *, 0x1018b608), 0x94700) >= 1 &&
           ai_records_write(h) && groups_write(h);
}

/* 0x100e2727: the AI's data read back (the tables made first when there are none) */
int32_t __cdecl ai_data_read(int32_t f)
{
    PlatMmio h = (PlatMmio)(uintptr_t)f;
    if (!GP(char *, 0x1018b604))
        ai_map_loaded();
    if (plat_mmio_read(h, GP(char *, 0x1018b604), 0xa4c) < 1)
        return 0;
    /* (ours) the group records as many as the saved game had: a game without computer
     * players (a network game resumed) made none */
    if (G(int32_t, 0x1017c898) != P(int32_t, GP(uint8_t *, 0x1018b604), 0xa3c)) {
        groups_free();
        if (!records_1017c888_alloc(P(int32_t, GP(uint8_t *, 0x1018b604), 0xa3c)))
            return 0;
    }
    return plat_mmio_read(h, GP(char *, 0x1018b610), 0x8ca00) >= 1 &&
           plat_mmio_read(h, GP(char *, 0x1018b600), 0x38a40) >= 1 && plat_mmio_read(h, GP(char *, 0x1018b608), 0x94700) >= 1 &&
           ai_records_read(h) && groups_read(h);
}
