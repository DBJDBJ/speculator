/* Must precede the first include of dbj_tlsf_pool.h/dbj_pools.h in
   this translation unit (both are #pragma once): that first include
   is the only one the preprocessor honors, so the implementation
   macro has to already be set by then, not added on a repeat include
   further down. */
#define DBJ_POOLS_IMPLEMENTATION
#include "utils/dbj_tab_pool.h"
#include "utils/dbj_browser_log.h"

#include <stdlib.h>
#include <string.h>

/* Explicit DBJ_MAKERESULT_IMPL, not the DBJ_MAKERESULT_IMPLEMENTATION
   flag -- see the comment in src/utils/hashmap.c for why. */
DBJ_MAKERESULT_IMPL(dbj_tlsf_block);

int tabPoolCreate(dbj_tlsf_pool *pool, void **block)
{
    *block = malloc(TAB_POOL_BYTES);
    if (!*block)
    {
        DBJ_ERR_LOG("tabPoolCreate: failed to allocate %d byte backing block", TAB_POOL_BYTES);
        return 0;
    }

    dbj_tlsf_result result = dbj_tlsf_pool_create(pool, *block, TAB_POOL_BYTES);
    if (dbj_result_is_err(result))
    {
        DBJ_ERR_LOG("tabPoolCreate: %s", dbj_tlsf_result_message(result));
        free(*block);
        *block = nullptr;
        return 0;
    }
    return 1;
}

void tabPoolDestroy(dbj_tlsf_pool *pool, void **block)
{
    if (!*block)
        return;
    dbj_tlsf_pool_destroy(pool);
    free(*block);
    *block = nullptr;
}

void *tabAlloc(dbj_tlsf_pool *pool, size_t size)
{
    dbj_tlsf_result result = dbj_tlsf_pool_alloc(pool, size);
    if (dbj_result_is_err(result))
        return nullptr;
    return dbj_tlsf_result_block(result);
}

void *tabCalloc(dbj_tlsf_pool *pool, size_t count, size_t size)
{
    void *block = tabAlloc(pool, count * size);
    if (block)
        memset(block, 0, count * size);
    return block;
}

char *tabStrdup(dbj_tlsf_pool *pool, const char *text)
{
    size_t length = strlen(text) + 1;
    char *copy = tabAlloc(pool, length);
    if (copy)
        memcpy(copy, text, length);
    return copy;
}

char *tabStrndup(dbj_tlsf_pool *pool, const char *text, size_t length)
{
    char *copy = tabAlloc(pool, length + 1);
    if (copy)
    {
        memcpy(copy, text, length);
        copy[length] = '\0';
    }
    return copy;
}

void tabFree(dbj_tlsf_pool *pool, void *block)
{
    dbj_tlsf_pool_free(pool, block);
}
