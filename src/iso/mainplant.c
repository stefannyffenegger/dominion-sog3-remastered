/* The game logic, 0x100e90da-0x100e9260: a player's main plant (iso+0xd6cb, one unit id per
 * player), where the units it builds come out. */
#include "iso_core.h"
#include "netsmall.h"
#include "sector.h"
#include "misc.h"
#include "mainplant.h"


/* 0x100e90da: unit `id` becomes player `player`'s main plant (-1: the local player) when it
 * is a plant (kinds 0x38-0x3b, 0x50-0x53, 0x64-0x67; in a network game only its owner's
 * call counts). Its +0x3e bit 26 is cleared; if it was the player's unit at 0xd6f9 another
 * takes that place; with `send` a network game hears of it */
void __cdecl main_plant_set(uint32_t id, int32_t send, uint32_t player)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    uint8_t kind = P(uint8_t, u, 0xc);
    if (player == 0xffffffff)
        player = I(uint32_t, 0x1b65);
    if (I(int32_t, 0x175) && !unit_is_local(id))
        return;
    if (!((kind >= 0x50 && kind <= 0x53) || (kind >= 0x64 && kind <= 0x67) || (kind >= 0x38 && kind <= 0x3b)))
        return;
    I(uint16_t, 0xd6cb + player * 2) = (uint16_t)id;
    if (P(uint32_t, u, 0x3e) >> 26 & 1)
        P(uint32_t, u, 0x3e) &= 0xfbffffff;
    if (I(uint16_t, 0xd6f9 + player * 2) == (id & 0xffff))
        player_replace_d6f9(id & 0xffff, player);
    if (I(int32_t, 0x175) && send)
        net_send_main_plant(id);
}

/* 0x100e8d86: a pad (types 100-0x67) of a local or single player sets its flag +0x3e bit
 * 26 to `on` (sent with `send` in a network game, 0xc5f); the local player's +0xd6f9 and
 * main plant entries for it are found again. Not reached by a test. */
void __cdecl unit_set_flag1a(uint32_t id, int32_t send, uint32_t on)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    uint8_t t = P(uint8_t, u, 0xc);
    if (P(int32_t, u, 0xc) <= 0x3f || P(int32_t, u, 0xc) >= 0xa0 || (I(int32_t, 0x175) && !unit_is_local(id)) || t <= 99 || t >= 0x68)
        return;
    P(uint32_t, u, 0x3e) = (P(uint32_t, u, 0x3e) & 0xfbffffff) | (on & 1) << 26;
    if (I(int32_t, 0x175) && send)
        net_send_msg_c5f((uint16_t)id, (uint8_t)on);
    uint32_t me = I(uint32_t, 0x1b65);
    if (I(uint16_t, 0xd6f9 + me * 2) == (id & 0xffff))
        player_replace_d6f9(id & 0xffff, me);
    if (I(uint16_t, 0xd6cb + me * 2) == (id & 0xffff))
        player_replace_d6cb(id & 0xffff, me);
}

/* 0x100e8f48: an aircraft (types 0x38-0x3b) of a local or single player becomes the local
 * player's +0xd6f9 unit (its bit 26 cleared; the main plant entry found again; sent with
 * `send` in a network game, 0xc3d). Not reached by a test. */
void __cdecl unit_set_d6f9(uint32_t id, int32_t send)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id & 0xffff);
    uint8_t t = P(uint8_t, u, 0xc);
    if ((P(int32_t, u, 0xc) >= 0x40 && P(int32_t, u, 0xc) <= 0x9f) || (I(int32_t, 0x175) && !unit_is_local(id)) || t <= 0x37 ||
        t >= 0x3c)
        return;
    uint32_t me = I(uint32_t, 0x1b65);
    I(uint16_t, 0xd6f9 + me * 2) = (uint16_t)id;
    if (P(uint32_t, u, 0x3e) >> 26 & 1)
        P(uint32_t, u, 0x3e) &= 0xfbffffff;
    if (I(uint16_t, 0xd6cb + me * 2) == (id & 0xffff))
        player_replace_d6cb(id & 0xffff, me);
    if (I(int32_t, 0x175) && send)
        net_send_msg_c3d((uint16_t)id);
}
