/* The game logic, 0x100e2a64-0x100e2df0: turning a player over to the computer. */
#include "iso_core.h"
#include "aiactivate.h"
#include "unitinfo.h"
#include "aiglue.h"
#include "aibase.h"
#include "debugtime.h"
#include "squadlist.h"
#include "aitask1.h"

#define AI GP(uint8_t *, 0x1018b604)
#define AI_SET(v_) GP_SET(uint8_t *, 0x1018b604, v_)
#define PLAYER(k) (AI + (k) * 0x143 + 0xc)
#define STR(a) ((const char *)ORIG_PTR(a))

/* 0x100e2a64: marks player `k` as set up, of race `race`, with its standing squads (+0x129,
 * +0x121, +0x125, +0x11d) and standing tasks */
int32_t __cdecl ai_player_reset(int32_t k, uint32_t race)
{
    if (!AI)
        return 0;
    uint8_t *p = PLAYER(k);
    iso_debug_print(0x10, STR(0x1015ab64), k, race);
    P(int32_t, p, 2) = 1;
    P(int32_t, p, 6) = 0;
    P(uint8_t, p, 1) = (uint8_t)race;
    P(uint16_t, p, 0x129) = (uint16_t)squad_new(k, 2, 0, 0);
    P(int32_t, p, 0x121) = squad_new(k, 2, 4, 0);
    P(int32_t, p, 0x125) = squad_new(k, 2, 5, 0);
    P(int32_t, p, 0x11d) = squad_new(k, 2, 3, 0);
    ai_squad_new(k, 1, 1);
    P(uint16_t, p, 0x119) = P(uint16_t, p, 0x129);
    task_new_scan(k, 2);
    task_new_recon(k, 0x19, 0xa);
    if (!I(uint8_t, 0x106a))
        ai_script_24b57(k, 0, 0);
    task_new_build(k, 3);
    task_new_base(k, 4);
    task_new_reserves(k, 5);
    task_new_16(k, 0x1e);
    return 1;
}

/* 0x100e2bf6: sets player `k`'s race */
int32_t __cdecl ai_player_race(int32_t k, uint32_t race)
{
    if (!AI)
        return 0;
    P(uint8_t, PLAYER(k), 1) = (uint8_t)race;
    return 1;
}

/* 0x100e2c82: makes player `k` a computer player of race `race` and difficulty `level`
 * (+0x5e); levels 0, 2 and up, and 3 and up set further script values */
int32_t __cdecl ai_player_computer(int32_t k, uint32_t race, int32_t level, int32_t value)
{
    if (!AI)
        return 0;
    uint8_t *p = PLAYER(k);
    char name[16];
    if (!P(int32_t, p, 2))
        ai_player_reset(k, race);
    iso_debug_print(0x10, STR(0x1015ab90), k, race, ai_attitude_name(level, name));
    P(int32_t, p, 6) = 1;
    P(uint8_t, p, 1) = (uint8_t)race;
    P(int32_t, p, 0x5e) = level;
    P(int32_t, p, 0xf2) = value;
    if (!P(int32_t, p, 0x5e))
        ai_script_24b57(k, 0, 0x64);
    if (P(int32_t, p, 0x5e) >= 2) {
        ai_script_24b57(k, 2, 0x23);
        ai_script_248c3(k, 0x17);
        ai_script_248c3(k, 0x21);
    }
    if (P(int32_t, p, 0x5e) >= 3)
        ai_script_2478b(k, 3);
    return 1;
}

/* 0x100e2db2: whether player `k` has been set up (+2) */
int32_t __cdecl ai_player_active(int32_t k)
{
    return AI ? P(int32_t, PLAYER(k), 2) : 0;
}
