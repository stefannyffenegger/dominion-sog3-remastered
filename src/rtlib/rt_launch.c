/* Engine core, 0x10022e5c-0x100236a0: running one command of a handler. The rest of the
 * range, launching an external program (the engine hid its window and came back once the
 * program's windows were gone) and run mode 2 (/k, whose window logged Windows off when it
 * closed), was dropped in step 3b: Dominion uses neither (HIDDEN_AND_UNUSED.md).
 * Rewritten from the original. */
#include "rtcore.h"
#include "rt.h"
#include "rt_launch.h"
#include "platform.h"

#define RU(off) R(U, off)
#define RB(off) R(uint8_t, off)

#define RT_CALL_DEPTH 0x3e07
#define RT_SCRIPT_INDEX 0x3f47
#define RT_SCRIPT_DEBUG 0x95d8

/* 0x10022e5c: runs command number `index` of handler `id` */
U __stdcall handler_run_at(U id, int index)
{
    if (!obj_is(id, 0xe))
        return 0;
    U *e = obj_entry(id);
    const uint8_t *c = (const uint8_t *)(uintptr_t)e[0];
    int left = (int)e[1];
    while (index > 0 && left > 0) {
        U size = script_cmd_size((const uint16_t *)c);
        if (!size)
            return 0;
        c += size;
        left -= (int)size;
        index--;
    }
    if (left < 1)
        return 0;
    RU(RT_SCRIPT_INDEX) = id;
    if (++RU(RT_CALL_DEPTH) < 30) {
        U r = cmd_exec(c, NULL);
        RU(RT_CALL_DEPTH)--;
        return r;
    }
    if (!RB(RT_SCRIPT_DEBUG)) {
        rt_fatal(0x3ea, 0);
        return 0;
    }
    return rt_script_error(0x6a, 0);
}
