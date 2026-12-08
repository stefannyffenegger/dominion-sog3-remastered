/* The game logic, 0x100b1dcb-0x100b2d8c: a player's unit count (+0x1b93, without kinds
 * 0x84-0x87 and bridges), the defeat check, the objects linked into the sector table
 * (each sector's first object at +4, the objects' links at +0xe/+0x10), and the path
 * sectors joined across a bridge. */
#include "iso_core.h"
#include "playerset.h"
#include "savegame.h"
#include "netexports.h"
#include "netbatch.h"
#include "debugtime.h"
#include "status.h"
#include "pathtable.h"
#include "playerstate.h"
#include "platform.h"
#include "strfmt.h"

#define OBJ(k) (IP(uint8_t *, 0x192c) + (k) * 0x12)

static int counted(uint8_t kind) { return (kind < 0x84 || kind > 0x87) && kind < 0x88; }

/* 0x100b1dcb, 0x100b1e2c: a unit of `kind` built / lost by the player */
void __cdecl player_unit_built(uint32_t p, uint8_t kind)
{
    if (counted(kind))
        I(int32_t, p * ISO_PLAYER_SIZE + 0x1b93)++;
}
void __cdecl player_unit_lost(uint32_t p, uint8_t kind)
{
    if (counted(kind))
        I(int32_t, p * ISO_PLAYER_SIZE + 0x1b93)--;
}

/* 0x100b2340: a player without units (or, with iso+0x158, without any) is defeated: in a
 * single player game the game ends (lost for the local player, won for the others); in a
 * network game the host announces it, frees the player's units and tells the others */
void __cdecl player_check_lost(uint8_t p)
{
    if (I(int32_t, 0x150) && (uint32_t)p != I(uint32_t, 0x1b65))
        return;
    int32_t n = I(int32_t, p * ISO_PLAYER_SIZE + 0x1b93);
    if (I(int32_t, 0x158))
        n = I(int32_t, p * ISO_PLAYER_SIZE + 0x1b8b);
    if (!I(int32_t, ISO_HAVE_SPRITES) || n)
        return;
    if (!I(int32_t, 0x175)) {
        game_over((uint32_t)p != I(uint32_t, 0x1b65), 0);
        return;
    }
    if (!I(int32_t, 0x148))
        return;
    for (uint8_t k = 0; k < 8; k++)
        iso_debug_print();
    char text[0x50];
    str_printf(text, (const char *)ORIG_PTR(0x10158124), g_iso + p * ISO_PLAYER_SIZE + 0x1b6d);
    status_text(text, 0);
    iso_debug_print();
    iso_debug_print();
    iso_debug_print();
    I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7) |= 0x100;
    iso_debug_print();
    player_beaten_mark(p);
    uint32_t left = game_continues();
    iso_debug_print();
    net_send_defeat(p, 1, 0);
    net_send_player_out(p, I(uint32_t, p * ISO_PLAYER_SIZE + 0x1b93) != 0, left);
    if ((uint32_t)p == I(uint32_t, 0x1b65))
        game_over(0, left);
}

/* 0x100b2715: takes object `o` out of the sector list (+4 its first object; an object's +0xe
 * the next, +0x10 the one before). Taking the first out leaves the new first's +0x10 on it */
void __cdecl object_unlink(uint8_t *o, uint32_t sector)
{
    uint8_t *s = IP(uint8_t *, 0xc2eb) + (sector & 0xffff) * 0x1e;
    iso_debug_print();
    if (P(int16_t, s, 4) == P(int16_t, o, 0xc)) {
        P(int16_t, s, 4) = P(int16_t, o, 0xe);
        iso_debug_print();
    } else {
        if (P(int16_t, o, 0xe) != -1 && P(uint32_t, OBJ(P(int16_t, o, 0xe)), 0))
            P(int16_t, OBJ(P(int16_t, o, 0xe)), 0x10) = P(int16_t, o, 0x10);
        if (P(int16_t, o, 0x10) != -1 && P(uint32_t, OBJ(P(int16_t, o, 0x10)), 0)) {
            P(int16_t, OBJ(P(int16_t, o, 0x10)), 0xe) = P(int16_t, o, 0xe);
            iso_debug_print();
        }
    }
    P(int16_t, o, 0x10) = -1;
    P(int16_t, o, 0xe) = P(int16_t, o, 0x10);
}

/* 0x100b2883: puts object `o` first in the sector list */
void __cdecl object_link(uint8_t *o, uint32_t sector)
{
    uint8_t *s = IP(uint8_t *, 0xc2eb) + (sector & 0xffff) * 0x1e;
    int16_t first = P(int16_t, s, 4);
    iso_debug_print();
    P(int16_t, o, 0xe) = -1;
    P(int16_t, o, 0x10) = P(int16_t, o, 0xe);
    if (first == -1) {
        P(int16_t, s, 4) = P(int16_t, o, 0xc);
    } else {
        P(int16_t, s, 4) = P(int16_t, o, 0xc);
        P(int16_t, OBJ(first), 0x10) = P(int16_t, o, 0xc);
        P(int16_t, o, 0xe) = first;
    }
}

/* 0x100b2623: links object k into (or with `how` 2 out of) the list of its sector */
void __cdecl object_sector(uint32_t k, int16_t how)
{
    uint8_t *o = OBJ(k & 0xffff);
    uint32_t s = (uint32_t)(((P(int16_t, o, 6) + I(int32_t, 0xd71e)) >> 8) << (I(uint8_t, 0xc2f5) & 0x1f)) +
                 (uint32_t)((P(int16_t, o, 4) + I(int32_t, 0xd709)) >> 8);
    if ((int32_t)s < 0 || (int32_t)s >= I(int32_t, 0xc2f1))
        return;
    if (how == 2)
        object_unlink(o, s);
    else
        object_link(o, s);
}

#define BRIDGE_END(a) G(int16_t, a)

/* 0x100b2953: in single player, joins (`destroyed` 0) or parts the path sectors at a
 * bridge's two ends, found by walking its segments (+0xf6 the next, +0xf8 the one before)
 * from `id`; each end is moved off the bridge by the direction offsets at 0x1015738c-
 * 0x101573a6 for its type (0x8c, 0x90, 0x98, 0x9c). The status text (iso+0xdea) says so */
void __cdecl bridge_link(uint32_t id, int32_t destroyed)
{
    void *units = IP(uint8_t **, ISO_UNITS); /* (an array of 4-byte pointers) */
    if (!I(int32_t, 0x154) || !PTR32_AT(uint8_t *, units, id) || (!P(int16_t, PTR32_AT(uint8_t *, units, id), 0xf6) && !P(int16_t, PTR32_AT(uint8_t *, units, id), 0xf8)))
        return;
    uint8_t *last = PTR32_AT(uint8_t *, units, P(uint16_t, PTR32_AT(uint8_t *, units, id), 0xf6));
    if (last) {
        while (last && P(int16_t, last, 0xf6))
            last = PTR32_AT(uint8_t *, units, P(uint16_t, last, 0xf6));
        if (last)
            id = P(uint16_t, last, 0x395);
    }
    uint8_t *first = PTR32_AT(uint8_t *, units, P(uint16_t, PTR32_AT(uint8_t *, units, id), 0xf8));
    while (first && P(int16_t, first, 0xf8))
        first = PTR32_AT(uint8_t *, units, P(uint16_t, first, 0xf8));
    int32_t x1 = P(int16_t, PTR32_AT(uint8_t *, units, id), 0x52), y1 = P(int16_t, PTR32_AT(uint8_t *, units, id), 0x54);
    int32_t x2 = P(int16_t, first, 0x52), y2 = P(int16_t, first, 0x54);
    int32_t near_x = BRIDGE_END(0x1015739c) + 1, near_y = BRIDGE_END(0x1015739e) + 1;
    int32_t far_x = BRIDGE_END(0x1015738c) * 2 - 1, far_y = BRIDGE_END(0x1015738e) * 2 - 1;
    switch (P(int32_t, PTR32_AT(uint8_t *, units, id), 0x10)) {
    case 0x8c:
        x1 += BRIDGE_END(0x101573a4) - 1;
        y1 += BRIDGE_END(0x101573a6) + 1;
        x2 += BRIDGE_END(0x10157394) * 2 + 1;
        y2 += BRIDGE_END(0x10157396) * 2 - 1;
        break;
    case 0x90:
        x1 += BRIDGE_END(0x10157394) * 2 + 1;
        y1 += BRIDGE_END(0x10157396) * 2 - 1;
        x2 += BRIDGE_END(0x101573a4) - 1;
        y2 += BRIDGE_END(0x101573a6) + 1;
        break;
    case 0x98:
    case 0x9c:
        if (x1 < x2) {
            x1 += near_x;
            y1 += near_y;
            x2 += far_x;
            y2 += far_y;
        } else {
            x1 += far_x;
            y1 += far_y;
            x2 += near_x;
            y2 += near_y;
        }
        break;
    }
    if (destroyed) {
        sector_remove_pair(x1, y1, x2, y2);
        str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x10158244), x1, y1, x2, y2);
    } else {
        sector_add_pair(x1, y1, x2, y2);
        str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x1015826c), x1, y1, x2, y2);
    }
}

/* 0x100b1e8d: whether the game goes on (under the lock 0x1017bc28 while the network thread
 * runs): the players still in (+0x2fc7 bit 9 set, bits 3 and 8 clear, +0x1b93) are the
 * mask; when one of them has a player outside its alliance (+0x1ba0) among them: 1. Else the
 * game is over for everyone: the local player wins when +0x1b69 is 1, the others are told
 * they are out (won), and +0x164 is set: 0. Not reached by a test. */
int32_t __cdecl game_continues(void)
{
    uint8_t mask = 0xff;
    int32_t fight = 0;
    if (I(int32_t, 0xd813))
        plat_mutex_lock((PlatMutex *)ORIG_PTR(0x1017bc28));
#define STILL_IN(p) ((I(uint16_t, (p) * ISO_PLAYER_SIZE + 0x2fc7) >> 9 & 1) && !(I(uint16_t, (p) * ISO_PLAYER_SIZE + 0x2fc7) >> 3 & 1) && \
               !(I(uint16_t, (p) * ISO_PLAYER_SIZE + 0x2fc7) >> 8 & 1) && I(int32_t, (p) * ISO_PLAYER_SIZE + 0x1b93))
    for (int32_t p = 0; p < I(int32_t, 0x1b1f); p++)
        if (STILL_IN(p))
            mask &= (uint8_t)~(1u << (p & 0x1f));
    for (int32_t p = 0; p < I(int32_t, 0x1b1f); p++)
        if (STILL_IN(p) && (uint8_t)(I(uint8_t, p * ISO_PLAYER_SIZE + 0x1ba0) | mask) != 0xff)
            fight = 1;
#undef STILL_IN
    if (!fight) {
        for (int32_t p = 0; p < I(int32_t, 0x1b1f); p++) {
            if (!I(int32_t, p * ISO_PLAYER_SIZE + 0x1b93))
                continue;
            if (I(int32_t, 0x1b65) == p) {
                if (I(int32_t, I(int32_t, 0x1b65) * ISO_PLAYER_SIZE + 0x1b69) == 1)
                    game_over(1, 0);
            } else {
                net_send_player_out((uint8_t)p, 1, 0);
            }
        }
        I(int32_t, 0x164) = 1;
    }
    if (I(int32_t, 0xd813))
        plat_mutex_unlock((PlatMutex *)ORIG_PTR(0x1017bc28));
    return fight;
}
