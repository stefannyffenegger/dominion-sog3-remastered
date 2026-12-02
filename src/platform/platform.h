/* The platform layer (docs/STEP3B_NATIVE.md, stage 2): everything our modules need from
 * the system goes through these functions. The first implementation (win32/) calls Windows
 * exactly as the modules did; a second one on SDL3 and POSIX follows in stage 3.
 *
 * Handles are pointers, 4 bytes in the 32-bit build, because some live in the original's
 * data (ISO's network events and thread). A PlatMutex is kept in place, in 24 bytes: the
 * size of a Windows CRITICAL_SECTION and of an i386 pthread_mutex_t. The original's data
 * holds five of them. */
#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdint.h>

#ifdef _WIN32
#define PLAT_CALL __stdcall
#else
#define PLAT_CALL
#endif

#define PLAT_FOREVER 0xffffffffu

/* ---- time ---- */

uint32_t plat_time_ms(void);    /* milliseconds since some start, wrapping (timeGetTime) */
uint32_t plat_time_real_ms(void);            /* the same, never overridden */
void plat_time_override(uint32_t (*fn)(void)); /* tests: plat_time_ms() of this module calls fn */
uint32_t plat_tick_count(void); /* the same, of the coarser system tick (GetTickCount) */
uint32_t plat_perf_low(void);   /* the low 32 bits of a fast counter, for seeds */
void plat_sleep(uint32_t ms);
int32_t plat_unix_time(void);   /* seconds since 1970 (UTC) */

/* the local date and time (laid out like Windows' SYSTEMTIME) */
typedef struct {
    uint16_t year, month, day_of_week, day, hour, minute, second, ms;
} PlatDateTime;
void plat_local_time(PlatDateTime *t);

uint32_t plat_process_id(void);

/* A one-shot timer that calls `fn` on a thread of its own after `ms`. 0 if none could be
 * started. */
uint32_t plat_timer_once(uint32_t ms, void (*fn)(void));
void plat_timer_cancel(uint32_t id);

/* ---- threads ---- */

typedef struct PlatThread *PlatThread;
typedef uint32_t(PLAT_CALL *PlatThreadFn)(void *arg);

PlatThread plat_thread_start(PlatThreadFn fn, void *arg); /* NULL on failure */
int plat_thread_wait(PlatThread t, uint32_t ms);          /* 1 once it has ended */
int plat_thread_exit_code(PlatThread t, uint32_t *code);  /* 1 once it has ended, with its code */
void plat_thread_exit(uint32_t code);                     /* ends the calling thread */
void plat_thread_kill(PlatThread t);
void plat_thread_close(PlatThread t);                     /* frees the handle; the thread runs on */

/* ---- locks ---- */

typedef struct {
    uint32_t opaque[6];
} PlatMutex;
void plat_mutex_init(PlatMutex *m);
void plat_mutex_lock(PlatMutex *m); /* recursive, like a critical section */
void plat_mutex_unlock(PlatMutex *m);
void plat_mutex_destroy(PlatMutex *m);

/* ---- events ---- */

typedef struct PlatEvent *PlatEvent;
PlatEvent plat_event_create(int manual_reset); /* starts unset */
void plat_event_set(PlatEvent e);
int plat_event_wait(PlatEvent e, uint32_t ms);                 /* 1 if set, 0 on time-out */
int plat_event_wait_any(int n, PlatEvent *e, uint32_t ms);     /* the index set, or -1 */
void plat_event_close(PlatEvent e);

/* ---- thread-local values and atomics ---- */

#define PLAT_TLS_NONE 0xffffffffu
uint32_t plat_tls_alloc(void);
void plat_tls_free(uint32_t slot);
void *plat_tls_get(uint32_t slot);
void plat_tls_set(uint32_t slot, void *value);

int32_t plat_atomic_xchg(volatile int32_t *p, int32_t v);
int32_t plat_atomic_cas(volatile int32_t *p, int32_t v, int32_t expected); /* returns the old value */

#endif
