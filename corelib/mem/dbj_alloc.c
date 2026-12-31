/*
    dbj_alloc.c -- only the initialization/construction code of the heap.
    The DBJ_ macros and both allocator implementations are in dbj_alloc.h.
*/
#include <dbj_alloc.h>
#include <dbj_simple_log.h>

#include <pthread.h>
#include <stdlib.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

bool      g_dbj_alloc_use_arena;
size_t    g_dbj_alloc_capacity;
dbj_arena g_dbj_alloc_arena;
tlsf_t    g_dbj_alloc_tlsf;
size_t    g_dbj_alloc_tlsf_used;
size_t    g_dbj_alloc_tlsf_peak;

/* The one region both allocators work in. */
static void *g_dbj_alloc_region;

/* On Linux a futex underneath: with no other thread waiting, lock and
   unlock are one atomic operation each and never enter the kernel. */
static pthread_mutex_t g_dbj_alloc_mutex = PTHREAD_MUTEX_INITIALIZER;

void dbj_alloc_lock(void)
{
    pthread_mutex_lock(&g_dbj_alloc_mutex);
}

void dbj_alloc_unlock(void)
{
    pthread_mutex_unlock(&g_dbj_alloc_mutex);
}

void dbj_alloc_init(bool use_arena, size_t bytes)
{
    g_dbj_alloc_use_arena = use_arena;

    /* The one libc malloc() behind every DBJ_MALLOC/etc. call. If it
       fails, capacity stays 0 and every DBJ_MALLOC returns nullptr. */
    g_dbj_alloc_region = malloc(bytes);
    if (!g_dbj_alloc_region)
        return;
    g_dbj_alloc_capacity = bytes;

    if (use_arena)
        dbj_arena_init(&g_dbj_alloc_arena, g_dbj_alloc_region, bytes);
    else
        g_dbj_alloc_tlsf = tlsf_create_with_pool(g_dbj_alloc_region, bytes);
}

void dbj_alloc_shutdown(void)
{
    size_t capacityBytes = dbj_alloc_capacity_bytes();
    size_t peakUsedBytes = dbj_alloc_peak_used_bytes();
    double peakUsedPercent = capacityBytes ? (100.0 * (double)peakUsedBytes / (double)capacityBytes) : 0.0;
    DBJ_SIMPLE_LOG("%s heap usage: peak %zu of %zu bytes (%.1f%%) -- raise %s in speculator.ini if this is close to 100%%",
                   dbj_alloc_name(), peakUsedBytes, capacityBytes, peakUsedPercent,
                   g_dbj_alloc_use_arena ? "speculator_arena" : "speculator_memory");

    if (g_dbj_alloc_tlsf)
        tlsf_destroy(g_dbj_alloc_tlsf);
    g_dbj_alloc_tlsf      = nullptr;
    g_dbj_alloc_tlsf_used = 0;
    g_dbj_alloc_tlsf_peak = 0;
    dbj_arena_init(&g_dbj_alloc_arena, nullptr, 0);

    free(g_dbj_alloc_region);
    g_dbj_alloc_region   = nullptr;
    g_dbj_alloc_capacity = 0;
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
