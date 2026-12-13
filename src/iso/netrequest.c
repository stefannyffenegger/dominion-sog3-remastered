/* The game logic, 0x10042c54-0x1004320f: the interface's requests in a network game: a
 * string of the host's to a player, building a unit, selling one (and how long a sale may
 * wait for the host), and a structure marked for sale. */
#include "iso_core.h"
#include "netresume.h"
#include "unitinfo.h"
#include "netunitin.h"
#include "netsellin.h"
#include "netrequest.h"
#include "netflags.h"
#include "view.h"
#include "imports.h"
#include "platform.h"
#include "strfmt.h"

#define dp_send ((uint32_t(__cdecl *)(uint32_t, uint32_t, int, int, const void *, size_t))imp_DPSendMsg)
#define receive_build_request ((uint32_t(__cdecl *)(uint8_t *, int32_t, BuildRequestMsg *))(void *)&net_receive_build_request)
#define receive_sell_request ((uint32_t(__cdecl *)(uint8_t *, int32_t, SellMsg *))(void *)&net_receive_sell_request)
#define WXP(i) ((const char *)(IP(uint8_t *, 0x18f0) + (int32_t)(i) * 0x104))
#define SELLING (1u << 29) /* unit +0x3e: a sale asked of the host, since +0x179 */
#define MSG_WXP_INFO 0xbb9
#define MSG_BUILD_REQUEST 0xc21
#define MSG_SELL_REQUEST 0xc3a

/* 0x10042c54: the host sends string `index` of its table at iso+0x18f0 (0x104 bytes each)
 * to player `to`. Returns what the send returns, or 0 */
uint32_t __stdcall IsoSendWXPInfoChange(uint8_t *iso, uint32_t to, int32_t index)
{
    g_iso_SET(iso);
    if (!IP(uint8_t *, 0x18f0) || !I(int32_t, 0x148) || !((uintptr_t)IP(uint8_t *, 0x18f0) + (uint32_t)index * 0x104))
        return 0;
    netresume_choose(to, index); /* (ours) */
    return dp_send(I(uint32_t, 0x1816), to, 1, MSG_WXP_INFO, WXP(index), (size_t)str_len(WXP(index)) + 1);
}

/* 0x10042d4f: build a unit: a player other than the host asks the host, otherwise it is
 * built here. `asked` (also iso+0xd908) makes the error show. Returns what the send or the
 * build returns */
uint32_t __stdcall IsoRequestAddUnit(uint8_t *iso, uint32_t player, uint8_t kind, uint8_t a4, uint32_t x,
                                     uint32_t y, uint32_t a7, uint8_t level, uint32_t asked, uint32_t flags)
{
    g_iso_SET(iso);
    BuildRequestMsg m = {0}; /* the original leaves the id unset */
    m.time = I(uint32_t, 0x17dd);
    m.asked = asked;
    m.player = player;
    m.kind = kind;
    m.a4 = a4;
    m.x = (uint16_t)x;
    m.y = (uint16_t)y;
    m.a7 = (uint8_t)a7;
    m.player_next = I(uint16_t, 0xd6cb + I(int32_t, 0x1b65) * 2);
    m.level = level;
    m.flags = flags;
    I(uint32_t, 0xd908) = asked;
    str_printf((char *)(g_iso + 0xdea), (const char *)ORIG_PTR(0x10139b14), player, x, y, a7);
    plat_debug_print((const char *)(g_iso + 0xdea));
    if (!I(int32_t, 0x148) && I(int32_t, 0x175))
        return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_BUILD_REQUEST, &m, sizeof m);
    return receive_build_request(iso, (int32_t)player + 1, &m);
}

/* 0x10042ef3: whether unit `id` still waits for the host to sell it: for 3 seconds, then
 * the wait ends (and its time starts over) */
int __cdecl net_sale_pending(uint32_t id)
{
    uint8_t *u = iso_unit(id & 0xffff);
    if (!(P(uint32_t, u, 0x3e) & SELLING))
        return 0;
    DWORD now = iso_time_ms();
    uint32_t since = P(uint32_t, u, 0x179);
    uint32_t waited = now < since ? now - since - 1 : now - since;
    if (waited < 3000)
        return 1;
    P(uint32_t, u, 0x3e) &= ~SELLING;
    P(uint32_t, u, 0x179) = now;
    return 0;
}

/* 0x10043010: sell unit `id`: deselected first; outside a network game it is sold, a
 * player other than the host asks the host (and notes the time), the host handles it as a
 * request from itself (its id, not plus 1). The sale is for now plus the network delay */
uint32_t __stdcall IsoSendSellUnitRequest(uint8_t *iso, uint32_t id)
{
    g_iso_SET(iso);
    id &= 0xffff;
    uint8_t *u = iso_unit(id);
    selection_remove(id, P(uint8_t, u, 0x14), 1);
    SellMsg m;
    m.tick = (uint32_t)net_delay();
    m.tick += I(uint32_t, 0x17dd);
    m.id = (uint16_t)id;
    if (!I(int32_t, 0x175)) {
        IsoSellUnit(iso, id);
        return 1;
    }
    if (!I(int32_t, 0x148)) {
        P(uint32_t, u, 0x3e) |= SELLING;
        P(uint32_t, u, 0x179) = iso_time_ms();
        return dp_send(I(uint32_t, 0x1816), 0, 1, MSG_SELL_REQUEST, &m, sizeof m);
    }
    return receive_sell_request(iso, I(int32_t, 0x1b65), &m);
}

/* 0x1004315b: marks structure `id` for sale (+0x3e bit 31; sell_marked sells them one at
 * a time while iso+0xd94a is set). Returns 0 when it is not a structure */
uint32_t __stdcall mark_for_sale(uint8_t *iso, uint32_t id)
{
    g_iso_SET(iso);
    uint8_t *u = iso_unit(id);
    if (!u || P(int32_t, u, 0xc) < 0x40 || P(int32_t, u, 0xc) > 0x9f)
        return 0;
    P(uint32_t, u, 0x3e) |= 0x80000000u;
    I(int32_t, 0xd94a) = 1;
    return 1;
}
