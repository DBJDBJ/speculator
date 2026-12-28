#pragma once
/*
    2026DEC24       (c) dbj@dbj.org

    dbj_alloc.h -- the single point where this codebase names its heap
    traffic: DBJ_MALLOC, DBJ_CALLOC, DBJ_REALLOC, DBJ_FREE, DBJ_STRDUP,
    DBJ_STRNDUP. Call sites never spell out malloc/calloc/realloc/
    free/strdup/strndup directly, so what backs them can change
    without touching a single call site.

    Two allocators, one of them active for the whole run:

      TLSF   third_party/tlsf. DBJ_FREE returns the block to the pool.
      ARENA  dbj_arena.h. DBJ_FREE does nothing, memory comes back only
             at exit.

    Both work inside one region, obtained with a single malloc() at
    startup. The macros expand to the direct call of each allocator,
    and a flag set once by dbj_alloc_init selects between them.
    See architecture/feasible/application/allocator_choice.md.

    Compile and link dbj_alloc.c (startup and exit code) and
    third_party/tlsf/tlsf.c into the program. dbj_alloc_init must run
    once, before any DBJ_MALLOC/etc. call and before any thread starts.

    Any thread may use the macros: neither allocator is thread-safe, so
    each call holds one lock while it touches allocator state.
*/
#include <dbj_required_compile_time.h>
#include <dbj_arena.h>
#include <dbj_defer.h>
#include <third_party/tlsf/tlsf.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

void dbj_alloc_init(bool use_arena, size_t bytes);
void dbj_alloc_shutdown(void);

/* Physical RAM free right now, read fresh -- for a one-line sizing
   hint at startup, not a safety mechanism. */
size_t dbj_alloc_available_ram_bytes(void);

/* The one heap lock. Not recursive: a function holding it must not call
   another function that takes it. */
void dbj_alloc_lock(void);
void dbj_alloc_unlock(void);

/* Allocator state. Set up by dbj_alloc.c, used by the inline functions
   below, not meant for call sites. */
extern bool      g_dbj_alloc_use_arena;
extern size_t    g_dbj_alloc_capacity;
extern dbj_arena g_dbj_alloc_arena;
extern tlsf_t    g_dbj_alloc_tlsf;
/* Bytes live in the TLSF pool, and their peak. TLSF's own
   TLSF_USED_SIZE_SUPPORT counters are off by default; tlsf_block_size()
   needs no such build flag. */
extern size_t    g_dbj_alloc_tlsf_used;
extern size_t    g_dbj_alloc_tlsf_peak;

// -----------------------------------------------------------------------------
// TLSF

/* The caller holds the lock. */
static inline void dbj_alloc_tlsf_track(size_t removed, size_t added)
{
    g_dbj_alloc_tlsf_used = g_dbj_alloc_tlsf_used - removed + added;
    if (g_dbj_alloc_tlsf_used > g_dbj_alloc_tlsf_peak)
        g_dbj_alloc_tlsf_peak = g_dbj_alloc_tlsf_used;
}

static inline void *dbj_alloc_tlsf_malloc(size_t size)
{
    if (!g_dbj_alloc_tlsf)
        return nullptr;

    dbj_alloc_lock();
    defer { dbj_alloc_unlock(); }

    void *block = tlsf_malloc(g_dbj_alloc_tlsf, size);
    if (block)
        dbj_alloc_tlsf_track(0, tlsf_block_size(block));
    return block;
}

static inline void dbj_alloc_tlsf_free(void *ptr)
{
    if (!g_dbj_alloc_tlsf || !ptr)
        return;

    dbj_alloc_lock();
    defer { dbj_alloc_unlock(); }

    dbj_alloc_tlsf_track(tlsf_block_size(ptr), 0);
    tlsf_free(g_dbj_alloc_tlsf, ptr);
}

static inline void *dbj_alloc_tlsf_realloc(void *ptr, size_t size)
{
    if (!g_dbj_alloc_tlsf)
        return nullptr;

    if (size == 0)
    {
        dbj_alloc_tlsf_free(ptr);
        return nullptr;
    }

    dbj_alloc_lock();
    defer { dbj_alloc_unlock(); }

    size_t old_size = ptr ? tlsf_block_size(ptr) : 0;
    void *block = tlsf_realloc(g_dbj_alloc_tlsf, ptr, size);
    if (block) /* on failure the original block is untouched */
        dbj_alloc_tlsf_track(old_size, tlsf_block_size(block));
    return block;
}

// -----------------------------------------------------------------------------
// ARENA

/* Sits in front of every arena block: an arena does not remember block
   sizes, and realloc needs one to know how much to copy. Aligned so
   the caller's bytes right after it are aligned for any type. */
typedef struct
{
    alignas(max_align_t) size_t size;
} dbj_alloc_arena_header;

static inline void *dbj_alloc_arena_malloc(size_t size)
{
    if (size == 0 || size > SIZE_MAX - sizeof(dbj_alloc_arena_header))
        return nullptr;

    dbj_alloc_lock();
    defer { dbj_alloc_unlock(); }

    dbj_alloc_arena_header *header = dbj_arena_alloc(
        &g_dbj_alloc_arena, sizeof *header + size, alignof(max_align_t));
    if (!header)
        return nullptr;

    header->size = size;
    return header + 1;
}

/* By design: an arena has no individual frees. */
static inline void dbj_alloc_arena_free(void *ptr)
{
    (void)ptr;
}

/* No lock of its own: the block belongs to the caller, only the malloc
   inside touches the arena. */
static inline void *dbj_alloc_arena_realloc(void *ptr, size_t size)
{
    if (!ptr)
        return dbj_alloc_arena_malloc(size);
    if (size == 0)
        return nullptr;

    size_t old_size = ((dbj_alloc_arena_header *)ptr - 1)->size;
    if (size <= old_size)
        return ptr;

    void *block = dbj_alloc_arena_malloc(size);
    if (block)
        memcpy(block, ptr, old_size);
    return block;
}

// -----------------------------------------------------------------------------
#define DBJ_MALLOC(size_) \
    (g_dbj_alloc_use_arena ? dbj_alloc_arena_malloc(size_) : dbj_alloc_tlsf_malloc(size_))

#define DBJ_REALLOC(ptr_, size_) \
    (g_dbj_alloc_use_arena ? dbj_alloc_arena_realloc(ptr_, size_) : dbj_alloc_tlsf_realloc(ptr_, size_))

#define DBJ_FREE(ptr_) \
    (g_dbj_alloc_use_arena ? dbj_alloc_arena_free(ptr_) : dbj_alloc_tlsf_free(ptr_))

#define DBJ_CALLOC(count_, size_) dbj_alloc_calloc(count_, size_)
#define DBJ_STRDUP(str_)          dbj_alloc_strdup(str_)
#define DBJ_STRNDUP(str_, size_)  dbj_alloc_strndup(str_, size_)

// These three only add to DBJ_MALLOC, so one version serves both allocators.

static inline void *dbj_alloc_calloc(size_t count, size_t size)
{
    if (size && count > SIZE_MAX / size)
        return nullptr;

    void *block = DBJ_MALLOC(count * size);
    if (block)
        memset(block, 0, count * size);
    return block;
}

static inline char *dbj_alloc_strndup(const char *str, size_t size)
{
    const char *end = memchr(str, '\0', size);
    size_t length = end ? (size_t)(end - str) : size;
    char *copy = DBJ_MALLOC(length + 1);
    if (copy)
    {
        memcpy(copy, str, length);
        copy[length] = '\0';
    }
    return copy;
}

static inline char *dbj_alloc_strdup(const char *str)
{
    return dbj_alloc_strndup(str, strlen(str));
}

// -----------------------------------------------------------------------------
// What the active allocator is and how full it is, for display and logs.

static inline const char *dbj_alloc_name(void)
{
    return g_dbj_alloc_use_arena ? "ARENA" : "TLSF";
}

/* The region's total size, as given to dbj_alloc_init. */
static inline size_t dbj_alloc_capacity_bytes(void)
{
    return g_dbj_alloc_capacity;
}

/* TLSF: bytes live right now. ARENA: bytes handed out so far. */
static inline size_t dbj_alloc_used_bytes(void)
{
    dbj_alloc_lock();
    defer { dbj_alloc_unlock(); }

    return g_dbj_alloc_use_arena ? g_dbj_alloc_arena.offset : g_dbj_alloc_tlsf_used;
}

/* The highest dbj_alloc_used_bytes has been: how much this workload
   actually needed. */
static inline size_t dbj_alloc_peak_used_bytes(void)
{
    dbj_alloc_lock();
    defer { dbj_alloc_unlock(); }

    return g_dbj_alloc_use_arena ? g_dbj_alloc_arena.high_water : g_dbj_alloc_tlsf_peak;
}
