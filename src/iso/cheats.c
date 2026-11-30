/* The game logic, 0x10052df4-0x10053a65: the cheat codes (IsoCheckCheatCodes). The list
 * and what is switched on are in HIDDEN_AND_UNUSED.md. Not reached by a test. */
#include "iso_core.h"
#include "buildinfo.h"
#include "buildinfo.h"
#include "buildqueue.h"
#include "buildtick.h"
#include "combat.h"
#include "events.h"
#include "netchat.h"
#include "netsmall.h"
#include "playerset.h"
#include "power.h"
#include "screen.h"
#include "vecscore.h"
#include "cheats.h"
#include "aifoot.h"

#define S(a) ((const char *)ORIG_PTR(a))
#define g_strcmpi ORIG(int(__cdecl *)(const char *, const char *), 0x100f5680)
#define g_strlen ORIG(uint32_t(__cdecl *)(const char *), 0x100f5750)
#define table_sum ORIG(uint32_t(__cdecl *)(const void *, uint32_t), 0x10112044) /* WAVEPLAY ordinal 48 */
#define change_colour ORIG(void(__cdecl *)(uint8_t *, uint32_t, int32_t), 0x100b18a7) /* in-game colour change */
#define MEN(p) I(int32_t, (p) * ISO_PLAYER_SIZE + 0x1b97)
#define MAT(p) I(int32_t, (p) * ISO_PLAYER_SIZE + 0x1b9b)

/* the local player's figures shown again when `player` is it and a human (+0x1b69 1) */
static void redraw_if_mine(uint32_t player)
{
    if (I(uint32_t, 0x1b65) == player && I(int32_t, player * ISO_PLAYER_SIZE + 0x1b69) == 1)
        I(uint8_t, 0xd696) = 1;
}

/* 0x10052df4 (exported): whether the text of script variable `var` is a cheat code for
 * `player` (30 codes of 30 bytes at 0x1013d368, case ignored) that is switched on: in single
 * player only LUSHEE, INFRARED, CAMERON, SETI, ZIPPER and the one at 0x15; in a network game
 * only the eight colours. Nothing for a local player out or gone in a network game. A code
 * that works also tells every other player in the match "CHEATING WITH ..." by chat and
 * sends the player's men and material. 1 when it worked, else 0. */
int32_t __stdcall IsoCheckCheatCodesC(uint8_t *iso, uint32_t var, uint32_t player)
{
    g_iso = iso;
    if (I(int32_t, 0x175)) {
        uint16_t f = I(uint16_t, I(int32_t, 0x1b65) * ISO_PLAYER_SIZE + 0x2fc7);
        if ((f >> 8 & 1) || (f >> 3 & 1))
            return 0;
    }
    DebugStr(S(0x1013d800), player);
    const char *text = RtGetVariableString(I(void *, ISO_APP), var);
    int32_t ok = 0;
    uint32_t code;
    for (code = 0; code < 0x1e; code++)
        if (!g_strcmpi(text, S(0x1013d368 + code * 0x1e))) {
            ok = 1;
            break;
        }
    if (!I(int32_t, 0x175)) {
        if (code != 0x1a && code != 6 && code != 9 && code != 0xb && code != 3 && code != 0x15)
            ok = 0;
    } else if ((code < 0xf || code > 0x12) && (code < 0x16 || code > 0x19)) {
        ok = 0;
    }
    char msg[80];
    msg[0] = 0;
    if (ok) {
        uint32_t me = I(uint32_t, 0x1b65);
        switch (code) {
        case 0:
            cheat_all_buildings(0, (uint8_t)player);
            wsprintfA(msg, S(0x1013d838));
            break;
        case 1:
            IsoRecalcBuildInfoC(iso, player);
            wsprintfA(msg, S(0x1013d854));
            break;
        case 2:
            G(uint32_t, 0x10118030) ^= 1;
            wsprintfA(msg, S(0x1013d874));
            break;
        case 3:
            G(uint32_t, 0x10153bd0) ^= 1;
            wsprintfA(msg, S(0x1013d888));
            break;
        case 4:
            for (uint8_t p = 0; p < 8; p++) {
                I(uint8_t, p * ISO_PLAYER_SIZE + 0x1baa) = 0xd;
                IsoUpdateIntfOptionsC(iso, p);
            }
            wsprintfA(msg, S(0x1013d8a0));
            break;
        case 5:
            IsoSetMenMatC(iso, (int32_t)player, 9999, 99999);
            redraw_if_mine(player);
            wsprintfA(msg, S(0x1013d8b8));
            break;
        case 6:
            G(uint32_t, 0x1013d6ec) ^= 1;
            set_fog(player, !G(uint32_t, 0x1013d6ec));
            I(int32_t, 300) = G(uint32_t, 0x1013d6ec) != 0;
            radar_show(I(int32_t, 300));
            wsprintfA(msg, S(G(uint32_t, 0x1013d6ec) ? 0x1013d8cc : 0x1013d8e4));
            break;
        case 7:
            if (!I(int32_t, 0xd837)) {
                I(int32_t, 0xd837) = 0x1e;
                DebugStr(S(0x1013d910));
            } else {
                I(int32_t, 0xd837) = 0;
                DebugStr(S(0x1013d900));
            }
            break;
        case 8:
            for (uint8_t k = 0; (int32_t)k < I(int32_t, 0x1b43); k++) {
                uint32_t id = I(uint32_t *, 0xd67a)[k];
                uint8_t *u;
                if (id && (u = I(uint8_t **, ISO_UNITS)[id]) && P(uint8_t, u, 0x14) == player)
                    P(uint8_t, u, 0x148) = 0x20;
            }
            wsprintfA(msg, S(0x1013d920));
            break;
        case 9:
            if (!I(int32_t, 0x175))
                for (uint8_t k = 0; (int32_t)k < I(int32_t, 0x1b43); k++) {
                    uint32_t id = I(uint32_t *, 0xd67a)[k];
                    uint8_t *u;
                    if (!id || !(u = I(uint8_t **, ISO_UNITS)[id]) || P(uint8_t, u, 0x14) == player)
                        continue;
                    unit_kill(id, 0x20, 1, 0);
                    if (!(P(uint32_t, u, 0x3e) >> 30 & 1)) {
                        score_unit_killed(P(uint32_t, u, 0x10), P(uint8_t, u, 0x14), P(uint8_t, u, 0x14));
                        P(uint32_t, u, 0x3e) |= 0x40000000;
                    }
                }
            break;
        case 10:
            G(uint32_t, 0x1013d6f0) ^= 1;
            power_mark_all(1);
            wsprintfA(msg, S(0x1013d930));
            break;
        case 0xb:
            I(uint32_t, 300) ^= 1;
            radar_show(I(int32_t, 300));
            wsprintfA(msg, S(0x1013d94c));
            break;
        case 0xc:
            I(uint32_t, 0x110) ^= 1;
            wsprintfA(msg, S(0x1013d960));
            break;
        case 0xd: {
            int32_t args[3] = {0, 0, 0};
            timer_set(0x309, I(int32_t, 0x17dd), 0, ORIG_PTR(0x100562c2), args);
            break;
        }
        case 0xe:
            ai_footprints(g_iso);
            break;
        case 0xf:
        case 0x10:
        case 0x11:
        case 0x12:
            change_colour(iso, me, (int32_t)code - 0xf);
            break;
        case 0x13:
            IsoSetMenMatC(iso, (int32_t)player, 0, 0);
            redraw_if_mine(player);
            wsprintfA(msg, S(0x1013d980));
            break;
        case 0x15:
            G(uint32_t, 0x1013d6f4) ^= 1;
            wsprintfA(msg, S(0x1013d998));
            break;
        case 0x16:
        case 0x17:
        case 0x18:
        case 0x19:
            change_colour(iso, me, (int32_t)code - 0x12);
            break;
        case 0x1a:
            MEN(player) += 0x1e;
            MAT(player) += 5000;
            IsoSetMenMatC(iso, (int32_t)player, MEN(player), MAT(player));
            redraw_if_mine(player);
            wsprintfA(msg, S(0x1013d9b0));
            break;
        case 0x1b:
            game_over(1, 0);
            break;
        case 0x1c:
            game_over(0, 0);
            break;
        case 0x1d: {
            uint8_t *t = I(uint8_t *, 0x18ec);
            uint8_t side = I(uint8_t, player * ISO_PLAYER_SIZE + 0x1b9f);
            uint8_t at = (uint8_t)((uint8_t)(side + 0x50) * (uint8_t)P(int32_t, t, 0x2c) + 2);
            P(uint32_t *, t, 0)[at] = 0x2f;
            I(uint32_t, 0xd8f8) = table_sum(P(void *, t, 0), (uint32_t)(P(int32_t, t, 0x2c) * P(int32_t, t, 0x28)));
            break;
        }
        }
    }
    if (ok && g_strlen(msg) && I(int32_t, 0x175)) {
        int32_t n = I(int32_t, 0x1b1f);
        for (uint8_t p = 0; (int32_t)p < n; p++) {
            uint16_t f = I(uint16_t, p * ISO_PLAYER_SIZE + 0x2fc7);
            if (p != I(uint32_t, 0x1b65) && (f >> 9 & 1) && !(f >> 3 & 1))
                net_chat_send(p, msg, 1);
        }
        uint32_t me = I(uint32_t, 0x1b65);
        net_send_player_res(me, (uint32_t)MEN(me), (uint32_t)MAT(me), 0);
    }
    return ok;
}

/* 0x100a2b0a: with `keep` 0 `player` may build every kind (+0x182, 0x29 bytes, all 2) and
 * its tech level (+0x1baa) is 13; the build bar is updated. Not reached by a test. */
void __cdecl cheat_all_buildings(uint8_t keep, uint8_t player)
{
    if (!keep) {
        for (int i = 0; i < 0x29; i++)
            I(uint8_t, player * 0x29 + i + 0x182) = 2;
        I(uint8_t, player * ISO_PLAYER_SIZE + 0x1baa) = 0xd;
    }
    IsoUpdateIntfOptionsC(g_iso, player);
}
