#pragma once
/*
    2026DEC24       (c) dbj@dbj.org

    dbj_alloc.h -- the single point where this codebase names its heap
    traffic: DBJ_MALLOC, DBJ_CALLOC, DBJ_REALLOC, DBJ_FREE, DBJ_STRDUP,
    DBJ_STRNDUP. Call sites never spell out malloc/calloc/realloc/
    free/strdup/strndup directly, so what backs them can change
    without touching a single call site.

    One process-wide heap: a dbj_arena.h block, carved out with a
    single malloc() at startup, handed whole to a dbj_pools.h (TLSF)
    instance. That one malloc() is the only libc heap call anywhere in
    this codebase -- everything else goes through TLSF's O(1)
    malloc/free/realloc inside that block.

        #define DBJ_ALLOC_IMPLEMENTATION   // in exactly one .c
        #include <dbj_alloc.h>

    dbj_alloc_init(bytes) must run once, before any DBJ_MALLOC/etc.
    call, same convention as dbj_config_load() in this project's own
    include/utils/dbj_config.h.
*/
#include <dbj_required_compile_time.h>
#include <dbj_arena.h>
#include <dbj_pools.h>

#include <stddef.h>

void  dbj_alloc_init(size_t bytes);
void  dbj_alloc_shutdown(void);

/* The arena's total size, as given to dbj_alloc_init. */
size_t dbj_alloc_capacity_bytes(void);

/* Peak bytes ever live inside the pool at once (tracked via
   tlsf_block_size at every successful alloc/realloc/free, not read
   back from the arena -- the arena itself is handed to TLSF whole in
   one bump at init, so its own high-water mark is always the full
   capacity and says nothing about real TLSF usage). Answers "how much
   did this workload actually need", independent of what is still live
   right now. */
size_t dbj_alloc_peak_used_bytes(void);

/* Bytes live inside the pool right now, this instant -- not the peak. */
size_t dbj_alloc_used_bytes(void);

/* Physical RAM free right now, read fresh -- for a one-line sizing
   hint at startup, not a safety mechanism. */
size_t dbj_alloc_available_ram_bytes(void);

void  *dbj_alloc_malloc(size_t size);
void  *dbj_alloc_calloc(size_t count, size_t size);
void  *dbj_alloc_realloc(void *ptr, size_t size);
void   dbj_alloc_free(void *ptr);
char  *dbj_alloc_strdup(const char *str);
char  *dbj_alloc_strndup(const char *str, size_t size);

#define DBJ_MALLOC(size_)         dbj_alloc_malloc(size_)
#define DBJ_CALLOC(count_, size_) dbj_alloc_calloc(count_, size_)
#define DBJ_REALLOC(ptr_, size_)  dbj_alloc_realloc(ptr_, size_)
#define DBJ_FREE(ptr_)            dbj_alloc_free(ptr_)
#define DBJ_STRDUP(str_)          dbj_alloc_strdup(str_)
#define DBJ_STRNDUP(str_, size_)  dbj_alloc_strndup(str_, size_)

#ifdef DBJ_ALLOC_IMPLEMENTATION

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

static dbj_arena g_dbj_arena;
static tlsf_t     g_dbj_tlsf;

/* Running total and its peak, kept by this file alone -- not TLSF's
   own TLSF_USED_SIZE_SUPPORT counters. Those live inside dbj_pools.h's
   implementation block, which is compiled once per TU on that TU's
   first #include of it; a TU that includes dbj_pools.h before this
   file (as corelib_smoke_test.c does, for its own TLSF tests) would
   have already locked TLSF_USED_SIZE_SUPPORT at its default of 0 by
   the time this file's #define could reach it. tlsf_block_size(),
   unlike tlsf_used_size(), is declared unconditionally, so tracking
   through it has no such cross-file ordering hazard. */
static size_t g_dbj_alloc_used;
static size_t g_dbj_alloc_peak_used;

static void dbj_alloc_track_grow(size_t added)
{
    g_dbj_alloc_used += added;
    if (g_dbj_alloc_used > g_dbj_alloc_peak_used)
        g_dbj_alloc_peak_used = g_dbj_alloc_used;
}

static void dbj_alloc_track_shrink(size_t removed)
{
    g_dbj_alloc_used -= removed;
}

void dbj_alloc_init(size_t bytes)
{
    /* The one and only libc malloc() call in this codebase: the raw
       backing block every DBJ_MALLOC/etc. call is ultimately carved
       out of. */
    void *memory = malloc(bytes);
    dbj_arena_init(&g_dbj_arena, memory, memory ? bytes : 0);

    if (!memory)
        return;

    void *region = dbj_arena_alloc(&g_dbj_arena, bytes, alignof(max_align_t));
    g_dbj_tlsf = tlsf_create_with_pool(region, bytes);
}

void dbj_alloc_shutdown(void)
{
    if (g_dbj_tlsf)
        tlsf_destroy(g_dbj_tlsf);
    g_dbj_tlsf = nullptr;

    free(g_dbj_arena.base);
    dbj_arena_init(&g_dbj_arena, nullptr, 0);
}

size_t dbj_alloc_capacity_bytes(void)
{
    return g_dbj_arena.capacity;
}

size_t dbj_alloc_peak_used_bytes(void)
{
    return g_dbj_alloc_peak_used;
}

size_t dbj_alloc_used_bytes(void)
{
    return g_dbj_alloc_used;
}

size_t dbj_alloc_available_ram_bytes(void)
{
#if defined(_WIN32)
    MEMORYSTATUSEX status = {.dwLength = sizeof status};
    if (GlobalMemoryStatusEx(&status))
        return (size_t)status.ullAvailPhys;
#else
    long pages = sysconf(_SC_AVPHYS_PAGES);
    long page_size = sysconf(_SC_PAGE_SIZE);
    if (pages > 0 && page_size > 0)
        return (size_t)pages * (size_t)page_size;
#endif
    return 0;
}

void *dbj_alloc_malloc(size_t size)
{
    if (!g_dbj_tlsf)
        return nullptr;

    void *block = tlsf_malloc(g_dbj_tlsf, size);
    if (block)
        dbj_alloc_track_grow(tlsf_block_size(block));
    return block;
}

void *dbj_alloc_calloc(size_t count, size_t size)
{
    size_t total = count * size;
    void *block = dbj_alloc_malloc(total);
    if (block)
        memset(block, 0, total);
    return block;
}

void *dbj_alloc_realloc(void *ptr, size_t size)
{
    if (!g_dbj_tlsf)
        return nullptr;

    size_t oldSize = ptr ? tlsf_block_size(ptr) : 0;
    void *result = tlsf_realloc(g_dbj_tlsf, ptr, size);

    if (size == 0)
    {
        /* tlsf_realloc(ptr, 0) behaves like free: ptr is already gone. */
        if (ptr)
            dbj_alloc_track_shrink(oldSize);
        return result;
    }

    if (!result)
        return nullptr; /* the original block, if any, is untouched */

    if (ptr)
        dbj_alloc_track_shrink(oldSize);
    dbj_alloc_track_grow(tlsf_block_size(result));
    return result;
}

void dbj_alloc_free(void *ptr)
{
    if (!g_dbj_tlsf || !ptr)
        return;

    dbj_alloc_track_shrink(tlsf_block_size(ptr));
    tlsf_free(g_dbj_tlsf, ptr);
}

char *dbj_alloc_strdup(const char *str)
{
    size_t length = strlen(str) + 1;
    char *copy = dbj_alloc_malloc(length);
    if (copy)
        memcpy(copy, str, length);
    return copy;
}

char *dbj_alloc_strndup(const char *str, size_t size)
{
    size_t length = strnlen(str, size);
    char *copy = dbj_alloc_malloc(length + 1);
    if (copy)
    {
        memcpy(copy, str, length);
        copy[length] = '\0';
    }
    return copy;
}

#endif // DBJ_ALLOC_IMPLEMENTATION
