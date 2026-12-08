/* The platform layer on POSIX: time, timers, threads, locks, events, thread-local values,
 * atomics, memory and the modules linked into the program (../platform.h). Each function
 * behaves as the Windows call it stands for (win32/plat_thread.c). */
#include "../platform.h"
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

/* A PlatMutex holds a pthread mutex in place where it fits (32-bit: 24 bytes, a Windows
 * critical section's size, in the original's data); on 64-bit (a 40-byte mutex) it holds a
 * pointer to one of its own. */
#define MUTEX_IN_PLACE (sizeof(pthread_mutex_t) <= sizeof(PlatMutex))
_Static_assert(sizeof(pthread_mutex_t *) <= sizeof(PlatMutex), "a PlatMutex holds a mutex pointer");
static pthread_mutex_t *mutex_of(PlatMutex *m) { return MUTEX_IN_PLACE ? (pthread_mutex_t *)m : *(pthread_mutex_t **)m; }

#if UINTPTR_MAX > 0xffffffffu
/* 64-bit (step 3c): our threads run on stacks below 4 GB, as the game passes pointers to its
 * locals in 4-byte values. A stack is reused or freed once its thread has been joined: a
 * thread that ends is listed (by a key destructor, which runs however it ends) and joined
 * when the next thread starts. */
#define LOW_STACK (8u << 20)
typedef struct LowStart {
    void *(*fn)(void *);
    void *arg;
    void *stack;
} LowStart;
typedef struct Ended {
    pthread_t th;
    void *stack;
    struct Ended *next;
} Ended;
static pthread_mutex_t g_low_lock = PTHREAD_MUTEX_INITIALIZER;
static Ended *g_ended;
static pthread_key_t g_low_key;
static pthread_once_t g_low_once = PTHREAD_ONCE_INIT;

static void low_ended(void *stack)
{
    Ended *e = malloc(sizeof *e);
    if (!e)
        return; /* (the stack is lost) */
    e->th = pthread_self();
    e->stack = stack;
    pthread_mutex_lock(&g_low_lock);
    e->next = g_ended;
    g_ended = e;
    pthread_mutex_unlock(&g_low_lock);
}

static void low_init(void) { pthread_key_create(&g_low_key, low_ended); }

static void *low_start(void *p)
{
    LowStart s = *(LowStart *)p;
    free(p);
    pthread_setspecific(g_low_key, s.stack);
    return s.fn(s.arg);
}

static int thread_create(pthread_t *th, void *(*fn)(void *), void *arg)
{
    pthread_once(&g_low_once, low_init);
    void *stack = NULL;
    pthread_mutex_lock(&g_low_lock);
    while (g_ended) {
        Ended *e = g_ended;
        g_ended = e->next;
        pthread_join(e->th, NULL);
        if (stack)
            munmap(e->stack, LOW_STACK);
        else
            stack = e->stack;
        free(e);
    }
    pthread_mutex_unlock(&g_low_lock);
    if (!stack) {
        stack = mmap(NULL, LOW_STACK, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT | MAP_STACK, -1, 0);
        if (stack == MAP_FAILED)
            return -1;
        mprotect(stack, 4096, PROT_NONE); /* (a guard page) */
    }
    LowStart *s = malloc(sizeof *s);
    if (!s) {
        munmap(stack, LOW_STACK);
        return -1;
    }
    *s = (LowStart){fn, arg, stack};
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstack(&a, stack, LOW_STACK);
    int r = pthread_create(th, &a, low_start, s);
    pthread_attr_destroy(&a);
    if (r) {
        free(s);
        munmap(stack, LOW_STACK);
    }
    return r;
}
#endif

/* ---- time ---- */


static uint64_t mono_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

uint32_t plat_time_ms(void) { return (uint32_t)(mono_ns() / 1000000u); }
uint32_t plat_tick_count(void) { return plat_time_ms(); }
uint32_t plat_perf_low(void) { return (uint32_t)mono_ns(); }
uint32_t plat_process_id(void) { return (uint32_t)getpid(); }

void plat_sleep(uint32_t ms)
{
    if (!ms) {
        sched_yield();
        return;
    }
    struct timespec t = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000000L};
    while (nanosleep(&t, &t) && errno == EINTR)
        ;
}

int32_t plat_unix_time(void) { return (int32_t)time(NULL); }

void plat_local_time(PlatDateTime *d)
{
    struct timespec t;
    struct tm tm;
    clock_gettime(CLOCK_REALTIME, &t);
    localtime_r(&t.tv_sec, &tm);
    d->year = (uint16_t)(tm.tm_year + 1900);
    d->month = (uint16_t)(tm.tm_mon + 1);
    d->day_of_week = (uint16_t)tm.tm_wday;
    d->day = (uint16_t)tm.tm_mday;
    d->hour = (uint16_t)tm.tm_hour;
    d->minute = (uint16_t)tm.tm_min;
    d->second = (uint16_t)tm.tm_sec;
    d->ms = (uint16_t)(t.tv_nsec / 1000000L);
}

/* a deadline `ms` from now on the clock condition variables wait on */
static struct timespec deadline(uint32_t ms)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    t.tv_sec += (time_t)(ms / 1000);
    t.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (t.tv_nsec >= 1000000000L) {
        t.tv_sec++;
        t.tv_nsec -= 1000000000L;
    }
    return t;
}

static void cond_init(pthread_cond_t *c)
{
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(c, &a);
    pthread_condattr_destroy(&a);
}

/* Windows' x87 state for a new thread: 53-bit precision, as the program's start sets it (the
 * game logic's results depend on it) */
static void x87_windows(void)
{
    uint16_t cw;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    cw = (uint16_t)((cw & ~0x0300u) | 0x0200u);
    __asm__ volatile("fldcw %0" : : "m"(cw));
}

/* ---- one-shot timers (timeSetEvent with TIME_ONESHOT): a thread each ---- */

typedef struct Timer {
    uint32_t id, ms;
    void (*fn)(void);
    int cancelled, done;
    struct Timer *next;
} Timer;

static pthread_mutex_t g_timer_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_timer_cond;
static pthread_once_t g_timer_once = PTHREAD_ONCE_INIT;
static Timer *g_timers;
static uint32_t g_timer_next = 1;

static void timer_init(void) { cond_init(&g_timer_cond); }

static void timer_unlink(Timer *t)
{
    for (Timer **p = &g_timers; *p; p = &(*p)->next)
        if (*p == t) {
            *p = t->next;
            break;
        }
}

static void *timer_thread(void *arg)
{
    Timer *t = arg;
    x87_windows();
    struct timespec end = deadline(t->ms);
    pthread_mutex_lock(&g_timer_lock);
    while (!t->cancelled && pthread_cond_timedwait(&g_timer_cond, &g_timer_lock, &end) != ETIMEDOUT)
        ;
    int run = !t->cancelled;
    timer_unlink(t);
    pthread_mutex_unlock(&g_timer_lock);
    if (run)
        t->fn();
    free(t);
    return NULL;
}

uint32_t plat_timer_once(uint32_t ms, void (*fn)(void))
{
    pthread_once(&g_timer_once, timer_init);
    Timer *t = calloc(1, sizeof *t);
    if (!t)
        return 0;
    t->ms = ms;
    t->fn = fn;
    pthread_mutex_lock(&g_timer_lock);
    t->id = g_timer_next++;
    if (!g_timer_next)
        g_timer_next = 1;
    t->next = g_timers;
    g_timers = t;
    uint32_t id = t->id;
    pthread_t th;
#if UINTPTR_MAX > 0xffffffffu
    if (thread_create(&th, timer_thread, t)) {
        timer_unlink(t);
        free(t);
        id = 0;
    }
#else
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &a, timer_thread, t)) {
        timer_unlink(t);
        free(t);
        id = 0;
    }
    pthread_attr_destroy(&a);
#endif
    pthread_mutex_unlock(&g_timer_lock);
    return id;
}

void plat_timer_cancel(uint32_t id)
{
    pthread_once(&g_timer_once, timer_init);
    pthread_mutex_lock(&g_timer_lock);
    for (Timer *t = g_timers; t; t = t->next)
        if (t->id == id)
            t->cancelled = 1;
    pthread_cond_broadcast(&g_timer_cond);
    pthread_mutex_unlock(&g_timer_lock);
}

/* ---- threads ----
 * A handle stays valid until it is closed, and its thread's exit code readable after the
 * thread ended; the record is freed when both the thread and the handle are gone. */

struct PlatThread {
    pthread_t th;
    PlatThreadFn fn;
    void *arg;
    pthread_mutex_t lock;
    pthread_cond_t ended_cond;
    int ended, refs;
    uint32_t code;
};

static pthread_key_t g_self_key;
static pthread_once_t g_self_once = PTHREAD_ONCE_INIT;
static void self_init(void) { pthread_key_create(&g_self_key, NULL); }

static void thread_release(PlatThread t)
{
    pthread_mutex_lock(&t->lock);
    int left = --t->refs;
    pthread_mutex_unlock(&t->lock);
    if (!left) {
        pthread_mutex_destroy(&t->lock);
        pthread_cond_destroy(&t->ended_cond);
        free(t);
    }
}

static void thread_end(PlatThread t, uint32_t code)
{
    pthread_mutex_lock(&t->lock);
    if (!t->ended) {
        t->ended = 1;
        t->code = code;
    }
    pthread_cond_broadcast(&t->ended_cond);
    pthread_mutex_unlock(&t->lock);
}

static void thread_cleanup(void *arg) /* cancelled (plat_thread_kill) */
{
    PlatThread t = arg;
    thread_end(t, 0);
    thread_release(t);
}

static void *thread_main(void *arg)
{
    PlatThread t = arg;
    x87_windows();
    pthread_setspecific(g_self_key, t);
    uint32_t code = 0;
    pthread_cleanup_push(thread_cleanup, t);
    code = t->fn(t->arg);
    pthread_cleanup_pop(0);
    thread_end(t, code);
    thread_release(t);
    return NULL;
}

PlatThread plat_thread_start(PlatThreadFn fn, void *arg)
{
    pthread_once(&g_self_once, self_init);
    PlatThread t = calloc(1, sizeof *t);
    if (!t)
        return NULL;
    t->fn = fn;
    t->arg = arg;
    t->refs = 2; /* the thread and the handle */
    pthread_mutex_init(&t->lock, NULL);
    cond_init(&t->ended_cond);
#if UINTPTR_MAX > 0xffffffffu
    int failed = thread_create(&t->th, thread_main, t);
#else
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    int failed = pthread_create(&t->th, &a, thread_main, t);
    pthread_attr_destroy(&a);
#endif
    if (failed) {
        pthread_mutex_destroy(&t->lock);
        pthread_cond_destroy(&t->ended_cond);
        free(t);
        return NULL;
    }
    return t;
}

int plat_thread_wait(PlatThread t, uint32_t ms)
{
    pthread_mutex_lock(&t->lock);
    if (ms == PLAT_FOREVER) {
        while (!t->ended)
            pthread_cond_wait(&t->ended_cond, &t->lock);
    } else {
        struct timespec end = deadline(ms);
        while (!t->ended && pthread_cond_timedwait(&t->ended_cond, &t->lock, &end) != ETIMEDOUT)
            ;
    }
    int ended = t->ended;
    pthread_mutex_unlock(&t->lock);
    return ended;
}

int plat_thread_exit_code(PlatThread t, uint32_t *code)
{
    pthread_mutex_lock(&t->lock);
    int ended = t->ended;
    if (ended)
        *code = t->code;
    pthread_mutex_unlock(&t->lock);
    return ended;
}

void plat_thread_exit(uint32_t code)
{
    pthread_once(&g_self_once, self_init);
    PlatThread t = pthread_getspecific(g_self_key);
    if (!t) /* not one of ours: the program's own thread */
        pthread_exit(NULL);
    thread_end(t, code);
    pthread_exit(NULL); /* (the clean-up handler releases the thread's reference) */
}

void plat_thread_kill(PlatThread t)
{
    pthread_mutex_lock(&t->lock);
    int ended = t->ended;
    pthread_mutex_unlock(&t->lock);
    if (!ended)
        pthread_cancel(t->th);
}

void plat_thread_close(PlatThread t)
{
    if (t)
        thread_release(t);
}

/* ---- locks: recursive, like a critical section ---- */

void plat_mutex_init(PlatMutex *m)
{
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    if (!MUTEX_IN_PLACE)
        *(pthread_mutex_t **)m = malloc(sizeof(pthread_mutex_t));
    pthread_mutex_init(mutex_of(m), &a);
    pthread_mutexattr_destroy(&a);
}
void plat_mutex_lock(PlatMutex *m) { pthread_mutex_lock(mutex_of(m)); }
void plat_mutex_unlock(PlatMutex *m) { pthread_mutex_unlock(mutex_of(m)); }
void plat_mutex_destroy(PlatMutex *m)
{
    pthread_mutex_destroy(mutex_of(m));
    if (!MUTEX_IN_PLACE) {
        free(*(pthread_mutex_t **)m);
        *(pthread_mutex_t **)m = NULL;
    }
}

/* ---- events: one lock and condition for all of them, so a wait can watch several ---- */

struct PlatEvent {
    int manual, set;
};

static pthread_mutex_t g_event_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_event_cond;
static pthread_once_t g_event_once = PTHREAD_ONCE_INIT;
static void event_init(void) { cond_init(&g_event_cond); }

PlatEvent plat_event_create(int manual_reset)
{
    pthread_once(&g_event_once, event_init);
    PlatEvent e = calloc(1, sizeof *e);
    if (e)
        e->manual = manual_reset;
    return e;
}

void plat_event_set(PlatEvent e)
{
    pthread_mutex_lock(&g_event_lock);
    e->set = 1;
    pthread_cond_broadcast(&g_event_cond);
    pthread_mutex_unlock(&g_event_lock);
}

/* the first set event's index (an auto-reset one is reset), or -1; under g_event_lock */
static int event_take(int n, PlatEvent *e)
{
    for (int i = 0; i < n; i++)
        if (e[i]->set) {
            if (!e[i]->manual)
                e[i]->set = 0;
            return i;
        }
    return -1;
}

int plat_event_wait_any(int n, PlatEvent *e, uint32_t ms)
{
    pthread_once(&g_event_once, event_init);
    struct timespec end = deadline(ms == PLAT_FOREVER ? 0 : ms);
    pthread_mutex_lock(&g_event_lock);
    int found;
    while ((found = event_take(n, e)) < 0 && ms) {
        if (ms == PLAT_FOREVER)
            pthread_cond_wait(&g_event_cond, &g_event_lock);
        else if (pthread_cond_timedwait(&g_event_cond, &g_event_lock, &end) == ETIMEDOUT)
            ms = 0; /* one last look */
    }
    pthread_mutex_unlock(&g_event_lock);
    return found;
}

int plat_event_wait(PlatEvent e, uint32_t ms) { return plat_event_wait_any(1, &e, ms) == 0; }
void plat_event_close(PlatEvent e) { free(e); }

/* ---- thread-local values and atomics ---- */

uint32_t plat_tls_alloc(void)
{
    pthread_key_t k;
    return pthread_key_create(&k, NULL) ? PLAT_TLS_NONE : (uint32_t)k;
}
void plat_tls_free(uint32_t slot) { pthread_key_delete((pthread_key_t)slot); }
void *plat_tls_get(uint32_t slot) { return pthread_getspecific((pthread_key_t)slot); }
void plat_tls_set(uint32_t slot, void *value) { pthread_setspecific((pthread_key_t)slot, value); }

int32_t plat_atomic_xchg(volatile int32_t *p, int32_t v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
int32_t plat_atomic_cas(volatile int32_t *p, int32_t v, int32_t expected)
{
    __atomic_compare_exchange_n(p, &expected, v, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return expected; /* the old value either way */
}

/* ---- memory: whole pages, as VirtualAlloc; the sizes kept for freeing ---- */

typedef struct Region {
    void *p;
    size_t size;
    struct Region *next;
} Region;
static Region *g_regions;
static pthread_mutex_t g_region_lock = PTHREAD_MUTEX_INITIALIZER;

void *plat_mem_alloc_at(void *addr, uint32_t size)
{
    size_t n = ((size_t)size + 0xfff) & ~(size_t)0xfff;
    if (!n)
        return NULL;
    int low = 0;
#if UINTPTR_MAX > 0xffffffffu
    low = addr ? 0 : MAP_32BIT; /* (64-bit: below 2 GB, where the game's 4-byte fields reach) */
#endif
    void *p = mmap(addr, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | (addr ? MAP_FIXED_NOREPLACE : 0) | low, -1, 0);
    if (p == MAP_FAILED)
        return NULL;
    if (addr && p != addr) { /* (an old kernel took the address as a hint) */
        munmap(p, n);
        return NULL;
    }
    Region *r = malloc(sizeof *r);
    if (!r) {
        munmap(p, n);
        return NULL;
    }
    r->p = p;
    r->size = n;
    pthread_mutex_lock(&g_region_lock);
    r->next = g_regions;
    g_regions = r;
    pthread_mutex_unlock(&g_region_lock);
    return p;
}

void plat_mem_free(void *p)
{
    if (!p)
        return;
    pthread_mutex_lock(&g_region_lock);
    for (Region **q = &g_regions; *q; q = &(*q)->next)
        if ((*q)->p == p) {
            Region *r = *q;
            *q = r->next;
            munmap(r->p, r->size);
            free(r);
            break;
        }
    pthread_mutex_unlock(&g_region_lock);
}

int plat_mem_protect(void *p, uint32_t size, uint32_t prot)
{
    uintptr_t start = (uintptr_t)p & ~(uintptr_t)0xfff;
    uintptr_t end = ((uintptr_t)p + size + 0xfff) & ~(uintptr_t)0xfff;
    int m = (prot & PLAT_MEM_READ ? PROT_READ : 0) | (prot & PLAT_MEM_WRITE ? PROT_READ | PROT_WRITE : 0) |
            (prot & PLAT_MEM_EXEC ? PROT_EXEC : 0);
    return mprotect((void *)start, end - start, m) == 0;
}

/* IsBadReadPtr: the kernel copies it for us, and says if a page can't be read */
int plat_mem_readable(const void *p, uint32_t size)
{
    char buf[4096];
    const char *q = p;
    while (size) {
        uint32_t n = size < sizeof buf ? size : (uint32_t)sizeof buf;
        struct iovec local = {buf, n}, remote = {(void *)q, n};
        if (process_vm_readv(getpid(), &local, 1, &remote, 1, 0) != (ssize_t)n)
            return 0;
        q += n;
        size -= n;
    }
    return 1;
}

/* ---- the modules linked into the program (tools/mkmodule.py) ----
 * plat_module_load finds one by its file name; the first load runs the DllMain of the
 * modules it needs and then its own, as Windows' loader does. Their handles are records
 * here; the program's own handle is &g_program. */

#define MAX_MODULES 16
typedef struct {
    const PlatModuleInfo *info;
    int refs;
} Module;
static Module g_modules[MAX_MODULES];
static int g_program; /* (its address is the program's handle) */
static pthread_mutex_t g_module_lock = PTHREAD_MUTEX_INITIALIZER;

void *plat_program_module(void) { return &g_program; }

static const char *base_name(const char *path)
{
    const char *b = path;
    for (const char *p = path; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':')
            b = p + 1;
    return b;
}

/* the module of this file name ("ISO.R32"; ".dll" when it has no extension, as LoadLibrary) */
static Module *module_named(const char *name)
{
    const char *b = base_name(name);
    for (int i = 0; plat_native_modules[i] && i < MAX_MODULES; i++) {
        const char *f = plat_native_modules[i]->file;
        size_t n = strlen(f);
        if (!strcasecmp(b, f) || (!strchr(b, '.') && strlen(b) + 4 == n && !strncasecmp(b, f, n - 4) &&
                                  !strcasecmp(f + n - 4, ".dll"))) {
            g_modules[i].info = plat_native_modules[i];
            return &g_modules[i];
        }
    }
    return NULL;
}

static void module_free(Module *m);

/* a module linked into the program has this file name (the engine looks for a plugin's file
 * before loading it: plat_file.c answers for these as if they were there) */
int plat_module_linked(const char *name) /* (plat_file.c) */
{
    pthread_mutex_lock(&g_module_lock);
    int found = module_named(name) != NULL;
    pthread_mutex_unlock(&g_module_lock);
    return found;
}

static Module *module_load(const char *name)
{
    Module *m = module_named(name);
    if (!m)
        return NULL;
    if (m->refs++)
        return m;
    for (const char *const *d = m->info->deps; *d; d++)
        if (!module_load(*d)) {
            m->refs--;
            return NULL;
        }
    if (m->info->entry && !m->info->entry(m, 1 /* DLL_PROCESS_ATTACH */, NULL)) {
        m->refs = 1;
        module_free(m);
        return NULL;
    }
    return m;
}

static void module_free(Module *m)
{
    if (--m->refs)
        return;
    if (m->info->entry)
        m->info->entry(m, 0 /* DLL_PROCESS_DETACH */, NULL);
    for (const char *const *d = m->info->deps; *d; d++) {
        Module *dep = module_named(*d);
        if (dep && dep->refs)
            module_free(dep);
    }
}

PlatModule plat_module_load(const char *name)
{
    pthread_mutex_lock(&g_module_lock);
    Module *m = module_load(name);
    pthread_mutex_unlock(&g_module_lock);
    return (PlatModule)m;
}

void plat_module_free(PlatModule h)
{
    pthread_mutex_lock(&g_module_lock);
    Module *m = (Module *)h;
    if (m && m >= g_modules && m < g_modules + MAX_MODULES && m->refs)
        module_free(m);
    pthread_mutex_unlock(&g_module_lock);
}

/* by name, or by ordinal when the "name" is a number below 0x10000 (GetProcAddress) */
void *plat_module_symbol(PlatModule h, const char *name)
{
    Module *m = (Module *)h;
    if (!m || m < g_modules || m >= g_modules + MAX_MODULES || !m->info)
        return NULL;
    for (uint32_t i = 0; i < m->info->count; i++) {
        const PlatExport *e = &m->info->exports[i];
        if ((uintptr_t)name < 0x10000 ? e->ordinal == (uintptr_t)name : !strcmp(e->name, name))
            return e->addr;
    }
    return NULL;
}

uint32_t plat_image_path(const void *module, char *buf, uint32_t n); /* peimage.c */
uint32_t plat_game_path(const char *file, char *buf, uint32_t n);   /* plat_file.c */

/* a module's file: in the game folder, as Windows would have loaded it from there; the
 * program as dominion.exe, whose name the engine finds the scripts by */
uint32_t plat_module_path(const void *module, char *buf, uint32_t n)
{
    uint32_t len = plat_image_path(module, buf, n);
    if (len)
        return len;
    const Module *m = module;
    if (!module || module == &g_program)
        return plat_game_path("dominion.exe", buf, n);
    if (m >= g_modules && m < g_modules + MAX_MODULES && m->info)
        return plat_game_path(m->info->file, buf, n);
    return 0;
}

/* every function is the program's: the module of an address is the program */
uint32_t plat_module_path_of(const void *addr, char *buf, uint32_t n)
{
    (void)addr;
    return plat_game_path("dominion.exe", buf, n);
}
