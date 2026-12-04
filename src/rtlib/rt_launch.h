/* Engine core: run one command of a handler (rt_launch.c) */
#ifndef DOMINION_RTLIB_RT_LAUNCH_H
#define DOMINION_RTLIB_RT_LAUNCH_H

#include <stdint.h>
#include "wintypes.h"
#include "platform.h"

typedef uint32_t U;
U __stdcall handler_run_at(U id, int index);

#endif
