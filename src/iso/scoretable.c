/* The game logic, 0x1007eb87-0x1007f73e: the players' scores (+0x2fb9) and the score table
 * the end screen shows. A player's counters (0x1461 bytes each): per unit type (type / 2,
 * 16-bit) built +0x2e05, lost +0x2e59, killed +0x2ead, lost otherwise +0x2f01, captured
 * +0x2f55; their totals 0x52 bytes further (+0x2e57, +0x2eab, +0x2eff, +0x2f53, +0x2fa7);
 * men +0x2fb1 and materials +0x2fb5 gathered; +0x2fa9 a byte per player it beat. Not
 * reached by a test. */
#include "iso_core.h"
#include "vecscore.h"
#include "scoretable.h"

#define PL(p, type, off) I(type, (p) * ISO_PLAYER_SIZE + (off))

/* 0x1007f46e: the scores (outside network games, on the host, or with `force`): twice the
 * kills, plus the kills of the types listed at 0x1014754e, plus kills over losses, plus
 * materials / 100 and men / 50, plus 1000 for each player beaten; the player(s) with the
 * most units built over lost (at least 0) get 25 more */
void __cdecl stats_update(int32_t force)
{
    if (!force && I(int32_t, 0x175) && !I(int32_t, 0x148))
        return;
    int32_t net[8] = {0}, best = 0;
    for (int p = 0; p < 8; p++) {
        int16_t *score = &PL(p, int16_t, 0x2fb9);
        *score = (int16_t)(PL(p, int16_t, 0x2eff) * 2);
        int16_t extra = 0;
        for (int k = 0; k < 0x13; k++) {
            int8_t t = G(int8_t, 0x1014754e + k);
            if (t >= 0)
                extra = (int16_t)(extra + PL(p, int16_t, t * 2 + 0x2ead));
        }
        *score = (int16_t)(*score + extra);
        int32_t d = (int32_t)PL(p, uint16_t, 0x2eff) - (int32_t)PL(p, uint16_t, 0x2eab);
        *score = (int16_t)(*score + (d < 1 ? 0 : d));
        net[p] = (int32_t)PL(p, uint16_t, 0x2e57) - (int32_t)PL(p, uint16_t, 0x2eab);
        int32_t top = net[p] <= best ? best : net[p];
        *score = (int16_t)(*score + (int16_t)(PL(p, uint32_t, 0x2fb5) / 100));
        *score = (int16_t)(*score + (int16_t)(PL(p, uint32_t, 0x2fb1) / 0x32));
        for (int q = 0; q < 8; q++)
            if (q != p && PL(p, uint8_t, 0x2fa9 + q))
                *score = (int16_t)(*score + 1000);
        best = top;
    }
    for (int p = 0; p < 8; p++)
        if (net[p] == best)
            PL(p, int16_t, 0x2fb9) = (int16_t)(PL(p, int16_t, 0x2fb9) + 0x19);
}

/* the five counters of one type index `t` (one of the tables at 0x10147528/0x10147578) */
static void add_type(int p, int32_t t, uint32_t v[5], int lost_otherwise, int sum)
{
    uint32_t c[5] = {PL(p, uint16_t, t * 2 + 0x2e05), PL(p, uint16_t, t * 2 + 0x2e59), PL(p, uint16_t, t * 2 + 0x2ead),
                     PL(p, uint16_t, t * 2 + 0x2f01), PL(p, uint16_t, t * 2 + 0x2f55)};
    int n = 5;
    if (!lost_otherwise) { /* built, lost, killed, captured; the fifth left alone */
        c[3] = c[4];
        n = 4;
    }
    for (int i = 0; i < n; i++)
        v[i] = sum ? v[i] + c[i] : c[i];
}

/* 0x1007eb87 (exported): fills the score table resource `res` (rows: the score, then five
 * counters, then 1 for a player who beat someone) for `what`: high word 0 the totals
 * (built, lost, killed, lost otherwise, captured), 1 men, 2 materials, 3 and 4 a unit
 * group (byte 1 and byte 0 picking it in the table at 0x10147578; 7 and 7 all of the
 * group's types at 0x10147528: built, lost, killed, captured), 5 the same with "lost
 * otherwise" (and type 0x23 adding the type at +0x2e53) */
void __stdcall IsoUpdateScoreTableC(uint8_t *iso, uint32_t what, uint32_t res)
{
    g_iso_SET(iso);
    uint32_t kind = what >> 16, a = what >> 8 & 0xff, b = what & 0xff;
    if (!RtLoad(IP(void *, ISO_APP), res))
        return;
    uint32_t *t = PTR32_AT(uint32_t *, RtGetResource(IP(void *, ISO_APP), res), 0);
    stats_update(0);
    for (int p = 0; p < 8; p++) {
        table_set(t, PL(p, uint16_t, 0x2fb9), p, 0);
        uint32_t v[5] = {0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff};
        switch (kind) {
        case 0:
            v[0] = PL(p, uint16_t, 0x2e57);
            v[1] = PL(p, uint16_t, 0x2eab);
            v[2] = PL(p, uint16_t, 0x2eff);
            v[3] = PL(p, uint16_t, 0x2f53);
            v[4] = PL(p, uint16_t, 0x2fa7);
            break;
        case 1:
            v[0] = PL(p, uint32_t, 0x2fb1);
            break;
        case 2:
            v[0] = PL(p, uint32_t, 0x2fb5);
            break;
        case 3:
        case 4:
        case 5: {
            int full = kind == 5;
            v[0] = v[1] = v[2] = v[3] = 0;
            if (full)
                v[4] = 0;
            if (a == 7 && b == 7) {
                for (int k = 0; k < 0x13; k++) {
                    int32_t ty = G(int8_t, 0x10147528 + k + (kind - 3) * 0x13);
                    if (ty >= 0)
                        add_type(p, ty, v, full, 1);
                }
            } else {
                int32_t ty = G(int8_t, 0x10147578 + a * 6 + (kind * 3 - 9) * 8 + b);
                if (ty >= 0) {
                    add_type(p, ty, v, full, 0);
                    if (full && ty == 0x23) {
                        v[0] += PL(p, uint16_t, 0x2e53);
                        v[1] += PL(p, uint16_t, 0x2ea7);
                        v[2] += PL(p, uint16_t, 0x2efb);
                        v[3] += PL(p, uint16_t, 0x2f4f);
                        v[4] += PL(p, uint16_t, 0x2fa3);
                    }
                }
            }
            break;
        }
        }
        for (int i = 0; i < 5; i++)
            table_set(t, v[i], p, i + 1);
        table_set(t, 0, p, 6);
        for (int q = 0; q < 8; q++)
            if (PL(q, uint8_t, 0x2fa9 + p) == 1) {
                table_set(t, 1, p, 6);
                break;
            }
    }
}
