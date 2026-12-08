/* The game logic, 0x100f365b-0x100f39ac: a unit's repair icon. */
#include "iso_core.h"
#include "power.h"
#include "repairicon.h"
#include "imports.h"

#define HSL I(uint32_t, 0x181e)
#define ICON(slot) I(uint32_t, (slot) * 14 + 0xcf5c)
#define sprite_send ((void(__stdcall *)(uint32_t, uint32_t, int32_t, void *))imp_SpriteSendMessage)
#define sprite_post ((void(__stdcall *)(uint32_t, uint32_t, int32_t, void *))imp_SpritePostMessage)
#define sprite_level ((void(__stdcall *)(uint32_t, uint32_t, int32_t))imp_SpriteSetLevel)
#define sprite_process ((void(__cdecl *)(uint32_t, uint32_t, int32_t))imp_SpriteSetProcessMsgs)

/* 0x100f365b: unit `id`'s repair icon (+0x4e, a slot of the icon sprites) is put away, and
 * with `show` a new one is taken and placed over the unit at level 23000, blinking between
 * a frame and nothing: frame 3 or 5 (with or without `alt`), or 4 or 6 with `kind` */
void __cdecl repair_icon_set(uint16_t id, int32_t kind, int32_t show, int32_t alt)
{
    uint8_t *u = IPA(uint8_t *, ISO_UNITS, id);
    DebugStr((const char *)ORIG_PTR(0x1015be18), id, kind, show, alt);
    if (P(int16_t, u, 0x4e) > -1) {
        power_icon_hide(P(uint16_t, u, 0x4e));
        P(uint16_t, u, 0x4e) = 0xffff;
    }
    if (!show)
        return;
    P(int16_t, u, 0x4e) = (int8_t)power_icon_alloc();
    int16_t slot = P(int16_t, u, 0x4e);
    DebugStr((const char *)ORIG_PTR(0x1015be38), (int)P(int16_t, u, 0x4e));
    if (slot <= -1)
        return;
    sprite_process(HSL, ICON(slot), 1);
    G(int32_t, 0x1015727c) = P(int16_t, u, 0x52);
    G(int32_t, 0x10157280) = P(int16_t, u, 0x54);
    sprite_send(HSL, ICON(slot), 4, ORIG_PTR(0x10157278));
    sprite_level(HSL, ICON(slot), 23000);
    sprite_send(HSL, ICON(slot), 1, ORIG_PTR(0x10157334));
    uint8_t frame = kind ? (alt ? 4 : 6) : (alt ? 3 : 5);
    G(uint32_t, 0x101572c4) = frame;
    G(uint32_t, 0x101572c8) = frame;
    G(uint32_t, 0x101572cc) = 0;
    sprite_post(HSL, ICON(slot), 4, ORIG_PTR(0x101572c0));
    G(int32_t, 0x1015734c) = 0xfa;
    sprite_post(HSL, ICON(slot), 2, ORIG_PTR(0x10157348));
    sprite_post(HSL, ICON(slot), 1, ORIG_PTR(0x10157324));
    sprite_post(HSL, ICON(slot), 2, ORIG_PTR(0x10157348));
    sprite_post(HSL, ICON(slot), 4, ORIG_PTR(0x10157338));
}

/* 0x100f3951: whether icon sprite `slot` shows `frame` (its +0x74); 0 for no slot */
int32_t __cdecl repair_icon_is(int16_t slot, uint8_t frame)
{
    if (slot <= -1)
        return 0;
    return P(uint32_t, (uint8_t *)(uintptr_t)ICON(slot), 0x74) == frame;
}
