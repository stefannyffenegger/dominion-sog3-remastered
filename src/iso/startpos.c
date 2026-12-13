/* The game logic, 0x1005428f-0x1005462c: a network match's start positions. The host deals
 * the map's start tiles out at random and tells everyone; each machine then puts every
 * player's base object and starting units there. The 0x35-byte message: +4 the number of
 * starting units, then per slot (6 bytes from +5) x, y, facing and player (0xff: none). */
#include "iso_core.h"
#include "editor.h"
#include "ringtest.h"
#include "startpos.h"
#include "netstart.h"
#include "objects.h"
#include "engineexp.h"
#include "debugtime.h"
#include "skirmish.h"
#include "netresume.h"
#include "msgbox.h"
#include "crt.h"
#include "imports.h"

#define dp_num_players ((uint32_t(__cdecl *)(uint32_t))imp_DPGetNumPlayers)
#define dp_startup_info ((uint8_t(__cdecl *)(uint32_t, int, int))imp_DPGetStartUpInfo) /* DPGetStartUpInfo */

#define NET_SESSION I(uint32_t, 0x1816)
#define SLOT_X(m, s) P(int16_t, m, 5 + (s) * 6)
#define SLOT_Y(m, s) P(int16_t, m, 7 + (s) * 6)
#define SLOT_FACING(m, s) P(uint8_t, m, 9 + (s) * 6)
#define SLOT_PLAYER(m, s) P(uint8_t, m, 10 + (s) * 6)
#define START_X(p) I(int32_t, (p) * ISO_PLAYER_SIZE + 0x2dc3)
#define START_Y(p) I(int32_t, (p) * ISO_PLAYER_SIZE + 0x2dc7)

/* 0x1005428f: the host's start positions. The start tiles are the object table's (0x800
 * records of 0x12 bytes at iso+0x192c) of kinds 0x6f-0x77; each player in the match (network
 * flag 0x200) gets one of the first <players> at random, with a random facing. The number of
 * starting units comes from the session (1-10). Then the message goes out and is applied here.
 * 0 when this is not the host or there are fewer start tiles than players; the message's
 * memory is then not freed (kept). More than eight start tiles would overrun the original's
 * list; here they are kept in a larger one */
int __cdecl IsoHostSetStartLocations(void *iso)
{
    uint8_t *m = winmalloc(0x35, 1);
    g_iso_SET(iso);
    if (!I(int32_t, 0x148))
        return 0;
    int32_t tiles[0x800], taken[8] = {0}, found = 0;
    memset(tiles, 0xff, 8 * sizeof tiles[0]);
    uint8_t units = dp_startup_info(NET_SESSION, 7, 0);
    P(uint8_t, m, 4) = units;
    units = P(uint8_t, m, 4);
    if (units >= 10)
        units = 10;
    if (units <= 1)
        units = 1;
    P(uint8_t, m, 4) = units;
    for (int32_t i = 0; i < 0x800; i++) {
        uint16_t kind = P(uint16_t, IP(uint8_t *, 0x192c), i * 0x12 + 8);
        if (kind >= 0x6f && kind <= 0x77)
            tiles[found++] = i;
    }
    uint8_t players = (uint8_t)dp_num_players(NET_SESSION);
    DebugStr((const char *)ORIG_PTR(0x1013db08), found);   /* "start positions found = %d" */
    DebugStr((const char *)ORIG_PTR(0x1013db24), players); /* "number of players     = %d" */
    if (!players || players > found)
        return 0;
    crt_srand((uint32_t)crt_time(NULL));
    uint8_t p;
    for (p = 0; p < I(int32_t, 0x1b1f); p++) {
        if (!(I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7) >> 9 & 1))
            continue;
        for (int placed = 0; !placed;) {
            uint8_t s = (uint8_t)(crt_rand() % players);
            if (taken[s])
                continue;
            placed = 1;
            taken[s] = 1;
            int32_t t = tiles[s];
            SLOT_PLAYER(m, s) = p;
            SLOT_X(m, s) = (int16_t)(P(int16_t, IP(uint8_t *, 0x192c), t * 0x12 + 4) - 0x20);
            SLOT_Y(m, s) = (int16_t)(P(int16_t, IP(uint8_t *, 0x192c), t * 0x12 + 6) - 0x10);
            SLOT_FACING(m, s) = (uint8_t)(crt_rand() % 8);
        }
    }
    for (p = players; p < 8; p++)
        SLOT_PLAYER(m, p) = 0xff;
    for (p = 0; p < 8; p++)
        iso_debug_print(0x19, (const char *)ORIG_PTR(0x1013db40), SLOT_PLAYER(m, p), SLOT_X(m, p), SLOT_Y(m, p),
                    SLOT_FACING(m, p));
    if (netresume_send()) /* (ours) */
        P(uint8_t, m, 4) = RESUME_MARK;
    net_send_start_positions((uint32_t *)m);
    net_receive_start_positions(iso, I(int32_t, 0x1b65) + 1, m);
    winfree(m);
    return 1;
}

/* 0x1005462c: every slot's player gets its base object (kind 0x78 + its side, iso+0x1b9f)
 * at its start position, then its starting units on the free cells in rings around it
 * (ring_cells), their types from the table at 0x1013d6f8 plus the side, facing the slot's way.
 * Then this player tells the host it is ready. Returns 1 */
int __cdecl IsoPlaceEggStartsRemote(void *iso, void *msg)
{
    const uint8_t *m = msg;
    g_iso_SET(iso);
    dp_num_players(NET_SESSION); /* not kept */
    DebugStr((const char *)ORIG_PTR(0x1013db6c));                           /* "IsoPlaceEggStartsRemote()" */
    DebugStr((const char *)ORIG_PTR(0x1013db88), I(int32_t, 0x1b1b));       /* "pState->NumPlayers=%d" */
    DebugStr((const char *)ORIG_PTR(0x1013dba0), I(int32_t, 0x1b65));       /* "pState->PlayerId=%d" */
    if (P(uint8_t, m, 4) == RESUME_MARK) { /* (ours) a saved game instead of the start kits */
        if (!netresume_load())
            message_box(0, "The saved game could not be loaded.", "Dominion", 0);
        net_send_ready();
        return 1;
    }
    if (editor_active()) { /* (ours) the map editor: the map without anyone's start kit */
        net_send_ready();
        return 1;
    }
    I(uint8_t, 0xd90d) = P(uint8_t, m, 4);
    skirmish_starts_begin(); /* (ours: computer players) */
    for (int32_t s = 0; s < I(int32_t, 0x1b1f); s++) {
        if (SLOT_PLAYER(m, s) == 0xff)
            continue;
        iso_debug_print(0x19, (const char *)ORIG_PTR(0x1013dbb4), SLOT_PLAYER(m, s), SLOT_X(m, s), SLOT_Y(m, s),
                    SLOT_FACING(m, s));
        uint32_t p = SLOT_PLAYER(m, s);
        uint8_t side = I(uint8_t, p * ISO_PLAYER_SIZE + 0x1b9f);
        int32_t kind = side + 0x78;
        uint8_t *objs = IP(uint8_t *, 0x1930);
        int32_t info = P(int32_t, PTR32_AT(uint8_t *, objs, 0), P(int32_t, objs, 0x2c) * kind * 4 + 0xc);
        skirmish_start_begin((int32_t)p);
        IsoAddObjectC(iso, kind, START_X(p), START_Y(p), info, -1, -1);
        int32_t cells[20], at[2] = {START_X(p), START_Y(p)};
        for (int32_t n = 0, ring = 1; n < P(uint8_t, m, 4); ring++)
            n += ring_cells(at, ring, cells + n * 2, P(uint8_t, m, 4) - n);
        for (int32_t u = 0; u < P(uint8_t, m, 4); u++)
            IsoAddUnitC(iso, (int)p, (uint32_t)G(uint8_t, 0x1013d6f8 + u) + side, side, cells[u * 2],
                       (uint32_t)cells[u * 2 + 1], SLOT_FACING(m, s), 1, 0, 0);
        skirmish_start_end((int32_t)p);
    }
    skirmish_starts_done();
    net_send_ready(); /* the original passes this player's id, which it does not read */
    return 1;
}
