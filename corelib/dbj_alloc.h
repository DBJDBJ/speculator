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

/* Peak bytes ever demanded from the arena -- answers "how much did
   this workload actually need", independent of individual frees. */
size_t dbj_alloc_high_water(void);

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

static dbj_arena g_dbj_arena;
static tlsf_t     g_dbj_tlsf;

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

size_t dbj_alloc_high_water(void)
{
    return g_dbj_arena.high_water;
}

void *dbj_alloc_malloc(size_t size)
{
    if (!g_dbj_tlsf)
        return nullptr;
    return tlsf_malloc(g_dbj_tlsf, size);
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
    return tlsf_realloc(g_dbj_tlsf, ptr, size);
}

void dbj_alloc_free(void *ptr)
{
    if (g_dbj_tlsf)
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
