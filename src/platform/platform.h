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

#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#define PLAT_CALL __stdcall
#else
#define PLAT_CALL
/* ---- files ----
 * Paths are the game's own: Windows paths with backslashes, relative to the game folder or
 * absolute. The Windows implementation passes them on; the POSIX one will map them onto real
 * paths, ignoring case as Windows does. */

typedef struct PlatFile *PlatFile; /* NULL: could not be opened */
#define PLAT_READ 1
#define PLAT_WRITE 2
#define PLAT_SHARE_READ 4  /* others may read it meanwhile */
#define PLAT_SHARE_WRITE 8 /* and write */
enum { PLAT_OPEN_EXISTING, PLAT_CREATE_ALWAYS, PLAT_CREATE_NEW, PLAT_OPEN_ALWAYS };
enum { PLAT_SEEK_SET, PLAT_SEEK_CUR, PLAT_SEEK_END };

/* a time stamp as Windows keeps them: 100 ns units since 1601 (FILETIME) */
typedef struct {
    uint32_t low, high;
} PlatFileTime;

PlatFile plat_file_open(const char *path, uint32_t access, int how);
int plat_file_read(PlatFile f, void *buf, uint32_t n, uint32_t *done);  /* 1 on success */
int plat_file_write(PlatFile f, const void *buf, uint32_t n, uint32_t *done);
uint32_t plat_file_seek(PlatFile f, int32_t offset, int whence); /* PLAT_SEEK_*; the new position or 0xffffffff */
uint32_t plat_file_size(PlatFile f);                             /* 0xffffffff on failure */
int plat_file_times(PlatFile f, PlatFileTime *created, PlatFileTime *accessed, PlatFileTime *written);
int plat_file_set_times(PlatFile f, const PlatFileTime *created, const PlatFileTime *accessed,
                        const PlatFileTime *written);
void plat_file_close(PlatFile f);
const void *plat_file_map(PlatFile f); /* the whole file, read-only; NULL on failure */
void plat_file_unmap(const void *view);

#define PLAT_ATTR_READONLY 0x01
#define PLAT_ATTR_DIRECTORY 0x10
#define PLAT_ATTR_NORMAL 0x80
#define PLAT_ATTR_NONE 0xffffffffu /* no such file */
uint32_t plat_file_attributes(const char *path);
int plat_file_set_attributes(const char *path, uint32_t attributes);
int plat_file_delete(const char *path);

/* finding files by a pattern with * and ? (in the last part of the path only) */
typedef struct PlatFind *PlatFind; /* NULL: nothing found */
typedef struct {
    uint32_t attributes;
    uint32_t size;
    char name[260];
} PlatFindData;
PlatFind plat_find_first(const char *pattern, PlatFindData *d);
int plat_find_next(PlatFind f, PlatFindData *d); /* 0 when there are no more */
void plat_find_close(PlatFind f);

uint32_t plat_current_dir(char *buf, uint32_t n); /* the length, 0 on failure */
uint32_t plat_windows_dir(char *buf, uint32_t n); /* where the game's dominion.ini lives */
uint32_t plat_getenv(const char *name, char *buf, uint32_t n); /* the length, 0 if unset */
#define PLAT_DRIVE_CDROM 5
uint32_t plat_drive_type(const char *root); /* GetDriveType's numbers */

/* ---- buffered files with RIFF chunks (Windows' mmio functions) ---- */

typedef struct PlatMmio *PlatMmio; /* NULL: could not be opened */
#define PLAT_MMIO_READ 0x0
#define PLAT_MMIO_WRITE 0x1
#define PLAT_MMIO_READWRITE 0x2
#define PLAT_MMIO_PARSE 0x100  /* only makes the path full, in place */
#define PLAT_MMIO_DELETE 0x200 /* only deletes; non-NULL on success */
#define PLAT_MMIO_CREATE 0x1000
#define PLAT_MMIO_EXIST 0x4000 /* only checks; non-NULL if it exists */
#define PLAT_MMIO_ALLOCBUF 0x10000
#define PLAT_MMIO_FINDCHUNK 0x10
#define PLAT_MMIO_FINDRIFF 0x20
#define PLAT_MMIO_CREATERIFF 0x20
#define PLAT_FOURCC(a, b, c, d) ((uint32_t)(uint8_t)(a) | (uint32_t)(uint8_t)(b) << 8 | (uint32_t)(uint8_t)(c) << 16 | (uint32_t)(uint8_t)(d) << 24)

/* a chunk, laid out like Windows' MMCKINFO */
typedef struct {
    uint32_t id, size, type, data_offset, flags;
} PlatChunk;

PlatMmio plat_mmio_open(char *path, uint32_t flags);
int32_t plat_mmio_read(PlatMmio f, void *buf, int32_t n);        /* bytes read, -1 on failure */
int32_t plat_mmio_write(PlatMmio f, const void *buf, int32_t n);
int32_t plat_mmio_seek(PlatMmio f, int32_t offset, int whence);  /* the new position, -1 on failure */
uint32_t plat_mmio_close(PlatMmio f);
uint32_t plat_mmio_descend(PlatMmio f, PlatChunk *ck, const PlatChunk *parent, uint32_t flags); /* 0 on success */
uint32_t plat_mmio_ascend(PlatMmio f, PlatChunk *ck);
uint32_t plat_mmio_create_chunk(PlatMmio f, PlatChunk *ck, uint32_t flags);
uint32_t plat_mmio_rename(const char *from, const char *to);

/* ---- settings ---- */

/* .ini files (GetPrivateProfile*): a file without a folder is looked for in plat_windows_dir */
uint32_t plat_ini_int(const char *section, const char *key, int32_t def, const char *file);
uint32_t plat_ini_string(const char *section, const char *key, const char *def, char *buf, uint32_t n,
                         const char *file); /* the length */
int plat_ini_write(const char *section, const char *key, const char *value, const char *file);

/* the registry, which the scripts can use (roots as Windows' HKEY_* numbers) */
typedef struct PlatKey *PlatKey;
#define PLAT_HKEY_CURRENT_USER ((PlatKey)(uintptr_t)0x80000001u)
#define PLAT_HKEY_LOCAL_MACHINE ((PlatKey)(uintptr_t)0x80000002u)
#define PLAT_HKEY_CURRENT_CONFIG ((PlatKey)(uintptr_t)0x80000005u)
#define PLAT_REG_SZ 1
#define PLAT_REG_BINARY 3
int plat_reg_open(PlatKey root, const char *path, PlatKey *out); /* 0 on success */
int plat_reg_create(PlatKey root, const char *path, PlatKey *out);
int plat_reg_get(PlatKey k, const char *name, void *out, uint32_t *size);
int plat_reg_set(PlatKey k, const char *name, uint32_t type, const void *data, uint32_t size);
int plat_reg_delete_key(PlatKey k, const char *path);
int plat_reg_delete_value(PlatKey k, const char *name);
void plat_reg_close(PlatKey k);

/* ---- memory ---- */

#define PLAT_MEM_READ 1
#define PLAT_MEM_WRITE 2
#define PLAT_MEM_EXEC 4
void *plat_mem_alloc_at(void *addr, uint32_t size); /* zeroed, read-write; at addr (NULL: anywhere), NULL if not free */
void plat_mem_free(void *p);
int plat_mem_protect(void *p, uint32_t size, uint32_t prot);

/* ---- the original files as data, and modules ----
 * The original DLLs are mapped as data, as Windows' LoadLibraryEx(DONT_RESOLVE_DLL_REFERENCES)
 * does: their sections at their preferred base if it is free, relocated otherwise, with the
 * sections' protections (code only readable); no imports, no entry point. A mapped image's
 * base stands for it, as a module handle does (peimage.c, the same on every system). */

uint8_t *plat_image_map(const char *path); /* NULL on failure */
/* resource `id` of numeric `type` (the first language), or NULL */
const void *plat_image_resource(const uint8_t *image, uint32_t type, uint32_t id, uint32_t *size);
/* string resource `id` as LoadStringA gives it (Windows-1252): the length, 0 if missing */
int plat_image_string(const uint8_t *image, uint32_t id, char *buf, int n);
/* section `name` (".text"): its address and size (NULL, 0 if none) */
uint8_t *plat_image_section(const uint8_t *image, const char *name, uint32_t *size);
/* calls fn for each 32-bit address the relocation table lists (its place in the image) */
void plat_image_relocations(const uint8_t *image, void (*fn)(uint8_t *site, void *ctx), void *ctx);
/* every section writable (to change the image), and back to the loader's protections */
void plat_image_unprotect(const uint8_t *image);
void plat_image_protect(const uint8_t *image);

/* the file a module (one of ours, a mapped image, or NULL for the program) was loaded from */
uint32_t plat_module_path(const void *module, char *buf, uint32_t n);
uint32_t plat_module_path_of(const void *addr, char *buf, uint32_t n); /* of the module holding addr */

/* modules the engine loads by name (its plugins); a name table in a native build */
typedef struct PlatModule *PlatModule;
PlatModule plat_module_load(const char *name);
void *plat_module_symbol(PlatModule m, const char *name);
void plat_module_free(PlatModule m);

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

/* ---- files ----
 * Paths are the game's own: Windows paths with backslashes, relative to the game folder or
 * absolute. The Windows implementation passes them on; the POSIX one will map them onto real
 * paths, ignoring case as Windows does. */

typedef struct PlatFile *PlatFile; /* NULL: could not be opened */
#define PLAT_READ 1
#define PLAT_WRITE 2
#define PLAT_SHARE_READ 4  /* others may read it meanwhile */
#define PLAT_SHARE_WRITE 8 /* and write */
enum { PLAT_OPEN_EXISTING, PLAT_CREATE_ALWAYS, PLAT_CREATE_NEW, PLAT_OPEN_ALWAYS };
enum { PLAT_SEEK_SET, PLAT_SEEK_CUR, PLAT_SEEK_END };

/* a time stamp as Windows keeps them: 100 ns units since 1601 (FILETIME) */
typedef struct {
    uint32_t low, high;
} PlatFileTime;

PlatFile plat_file_open(const char *path, uint32_t access, int how);
int plat_file_read(PlatFile f, void *buf, uint32_t n, uint32_t *done);  /* 1 on success */
int plat_file_write(PlatFile f, const void *buf, uint32_t n, uint32_t *done);
uint32_t plat_file_seek(PlatFile f, int32_t offset, int whence); /* PLAT_SEEK_*; the new position or 0xffffffff */
uint32_t plat_file_size(PlatFile f);                             /* 0xffffffff on failure */
int plat_file_times(PlatFile f, PlatFileTime *created, PlatFileTime *accessed, PlatFileTime *written);
int plat_file_set_times(PlatFile f, const PlatFileTime *created, const PlatFileTime *accessed,
                        const PlatFileTime *written);
void plat_file_close(PlatFile f);
const void *plat_file_map(PlatFile f); /* the whole file, read-only; NULL on failure */
void plat_file_unmap(const void *view);

#define PLAT_ATTR_READONLY 0x01
#define PLAT_ATTR_DIRECTORY 0x10
#define PLAT_ATTR_NORMAL 0x80
#define PLAT_ATTR_NONE 0xffffffffu /* no such file */
uint32_t plat_file_attributes(const char *path);
int plat_file_set_attributes(const char *path, uint32_t attributes);
int plat_file_delete(const char *path);

/* finding files by a pattern with * and ? (in the last part of the path only) */
typedef struct PlatFind *PlatFind; /* NULL: nothing found */
typedef struct {
    uint32_t attributes;
    uint32_t size;
    char name[260];
} PlatFindData;
PlatFind plat_find_first(const char *pattern, PlatFindData *d);
int plat_find_next(PlatFind f, PlatFindData *d); /* 0 when there are no more */
void plat_find_close(PlatFind f);

uint32_t plat_current_dir(char *buf, uint32_t n); /* the length, 0 on failure */
uint32_t plat_windows_dir(char *buf, uint32_t n); /* where the game's dominion.ini lives */
uint32_t plat_getenv(const char *name, char *buf, uint32_t n); /* the length, 0 if unset */
#define PLAT_DRIVE_CDROM 5
uint32_t plat_drive_type(const char *root); /* GetDriveType's numbers */

/* ---- buffered files with RIFF chunks (Windows' mmio functions) ---- */

typedef struct PlatMmio *PlatMmio; /* NULL: could not be opened */
#define PLAT_MMIO_READ 0x0
#define PLAT_MMIO_WRITE 0x1
#define PLAT_MMIO_READWRITE 0x2
#define PLAT_MMIO_PARSE 0x100  /* only makes the path full, in place */
#define PLAT_MMIO_DELETE 0x200 /* only deletes; non-NULL on success */
#define PLAT_MMIO_CREATE 0x1000
#define PLAT_MMIO_EXIST 0x4000 /* only checks; non-NULL if it exists */
#define PLAT_MMIO_ALLOCBUF 0x10000
#define PLAT_MMIO_FINDCHUNK 0x10
#define PLAT_MMIO_FINDRIFF 0x20
#define PLAT_MMIO_CREATERIFF 0x20
#define PLAT_FOURCC(a, b, c, d) ((uint32_t)(uint8_t)(a) | (uint32_t)(uint8_t)(b) << 8 | (uint32_t)(uint8_t)(c) << 16 | (uint32_t)(uint8_t)(d) << 24)

/* a chunk, laid out like Windows' MMCKINFO */
typedef struct {
    uint32_t id, size, type, data_offset, flags;
} PlatChunk;

PlatMmio plat_mmio_open(char *path, uint32_t flags);
int32_t plat_mmio_read(PlatMmio f, void *buf, int32_t n);        /* bytes read, -1 on failure */
int32_t plat_mmio_write(PlatMmio f, const void *buf, int32_t n);
int32_t plat_mmio_seek(PlatMmio f, int32_t offset, int whence);  /* the new position, -1 on failure */
uint32_t plat_mmio_close(PlatMmio f);
uint32_t plat_mmio_descend(PlatMmio f, PlatChunk *ck, const PlatChunk *parent, uint32_t flags); /* 0 on success */
uint32_t plat_mmio_ascend(PlatMmio f, PlatChunk *ck);
uint32_t plat_mmio_create_chunk(PlatMmio f, PlatChunk *ck, uint32_t flags);
uint32_t plat_mmio_rename(const char *from, const char *to);

/* ---- settings ---- */

/* .ini files (GetPrivateProfile*): a file without a folder is looked for in plat_windows_dir */
uint32_t plat_ini_int(const char *section, const char *key, int32_t def, const char *file);
uint32_t plat_ini_string(const char *section, const char *key, const char *def, char *buf, uint32_t n,
                         const char *file); /* the length */
int plat_ini_write(const char *section, const char *key, const char *value, const char *file);

/* the registry, which the scripts can use (roots as Windows' HKEY_* numbers) */
typedef struct PlatKey *PlatKey;
#define PLAT_HKEY_CURRENT_USER ((PlatKey)(uintptr_t)0x80000001u)
#define PLAT_HKEY_LOCAL_MACHINE ((PlatKey)(uintptr_t)0x80000002u)
#define PLAT_HKEY_CURRENT_CONFIG ((PlatKey)(uintptr_t)0x80000005u)
#define PLAT_REG_SZ 1
#define PLAT_REG_BINARY 3
int plat_reg_open(PlatKey root, const char *path, PlatKey *out); /* 0 on success */
int plat_reg_create(PlatKey root, const char *path, PlatKey *out);
int plat_reg_get(PlatKey k, const char *name, void *out, uint32_t *size);
int plat_reg_set(PlatKey k, const char *name, uint32_t type, const void *data, uint32_t size);
int plat_reg_delete_key(PlatKey k, const char *path);
int plat_reg_delete_value(PlatKey k, const char *name);
void plat_reg_close(PlatKey k);

/* ---- memory ---- */

#define PLAT_MEM_READ 1
#define PLAT_MEM_WRITE 2
#define PLAT_MEM_EXEC 4
void *plat_mem_alloc_at(void *addr, uint32_t size); /* zeroed, read-write; at addr (NULL: anywhere), NULL if not free */
void plat_mem_free(void *p);
int plat_mem_protect(void *p, uint32_t size, uint32_t prot);

/* ---- the original files as data, and modules ----
 * The original DLLs are mapped as data, as Windows' LoadLibraryEx(DONT_RESOLVE_DLL_REFERENCES)
 * does: their sections at their preferred base if it is free, relocated otherwise, with the
 * sections' protections (code only readable); no imports, no entry point. A mapped image's
 * base stands for it, as a module handle does (peimage.c, the same on every system). */

uint8_t *plat_image_map(const char *path); /* NULL on failure */
/* resource `id` of numeric `type` (the first language), or NULL */
const void *plat_image_resource(const uint8_t *image, uint32_t type, uint32_t id, uint32_t *size);
/* string resource `id` as LoadStringA gives it (Windows-1252): the length, 0 if missing */
int plat_image_string(const uint8_t *image, uint32_t id, char *buf, int n);
/* section `name` (".text"): its address and size (NULL, 0 if none) */
uint8_t *plat_image_section(const uint8_t *image, const char *name, uint32_t *size);
/* calls fn for each 32-bit address the relocation table lists (its place in the image) */
void plat_image_relocations(const uint8_t *image, void (*fn)(uint8_t *site, void *ctx), void *ctx);
/* every section writable (to change the image), and back to the loader's protections */
void plat_image_unprotect(const uint8_t *image);
void plat_image_protect(const uint8_t *image);

/* the file a module (one of ours, a mapped image, or NULL for the program) was loaded from */
uint32_t plat_module_path(const void *module, char *buf, uint32_t n);
uint32_t plat_module_path_of(const void *addr, char *buf, uint32_t n); /* of the module holding addr */

/* modules the engine loads by name (its plugins); a name table in a native build */
typedef struct PlatModule *PlatModule;
PlatModule plat_module_load(const char *name);
void *plat_module_symbol(PlatModule m, const char *name);
void plat_module_free(PlatModule m);

#endif
