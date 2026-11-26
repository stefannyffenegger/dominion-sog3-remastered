/* The game logic, 0x100313e0-0x1003150d: a unit killed by a network message. */
#include "iso_core.h"
#include "netkill.h"

#define unit_order ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int), 0x1009cc91)
#define unit_set_state ORIG(void(__cdecl *)(uint32_t, char), 0x1009ce9f)
#define unit_set_action ORIG(void(__cdecl *)(uint32_t, uint32_t, int, int), 0x1009cf5b)
#define structure_wreck ORIG(void(__cdecl *)(uint32_t, int), 0x100b2953)
#define structure_kill ORIG(void(__cdecl *)(uint32_t, uint32_t, int), 0x1000f85e)

/* 0x100313e0: unit `id` dies, killed by `by`. A wall piece (classes 0x88-0x9c) is wrecked;
 * any other unit gets the dying order and action (0x1a). Bit 17 of its flags takes `flag`. */
void __cdecl net_kill_unit(uint32_t id, uint32_t by, uint32_t unused, uint32_t flag)
{
    uint8_t *u = iso_unit((int)id);
    (void)unused;
    if (!u)
        return;
    P(uint32_t, u, U_FLAGS) = (P(uint32_t, u, U_FLAGS) & 0xfffdffff) | (flag & 1) << 17;
    P(uint32_t, u, U_FLAGS) &= 0xfffffffd;
    P(uint32_t, u, U_FLAGS) &= 0xfffffffe;
    P(uint8_t, u, 0x158) = 0;
    P(uint16_t, u, 0xd6) = 0;
    if (P(int32_t, u, U_CLASS) < 0x88 || P(int32_t, u, U_CLASS) > 0x9c) {
        unit_order(id, by, 1, 0);
        unit_set_state(id, 0x1a);
        unit_set_action(id, 0x1a, 1, 0);
        P(uint32_t, u, 0x10e) |= 0x100000;
    } else {
        structure_wreck(id, 1);
        structure_kill(id, by, 0);
    }
}
