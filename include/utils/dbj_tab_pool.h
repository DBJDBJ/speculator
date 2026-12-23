#ifndef DBJ_TAB_POOL_H
#define DBJ_TAB_POOL_H

#include <dbj_tlsf_pool.h>

#include <stddef.h>

/* Backing block size for one Tab's pool. A tab's DOM, attribute
   hashmap, CSOM and LAYOUT tree all come out of this one block and
   die together when the tab closes or navigates away. */
#define TAB_POOL_BYTES (8 * 1024 * 1024)

int tabPoolCreate(dbj_tlsf_pool *pool, void **block);
void tabPoolDestroy(dbj_tlsf_pool *pool, void **block);

void *tabAlloc(dbj_tlsf_pool *pool, size_t size);
void *tabCalloc(dbj_tlsf_pool *pool, size_t count, size_t size);
char *tabStrdup(dbj_tlsf_pool *pool, const char *text);
char *tabStrndup(dbj_tlsf_pool *pool, const char *text, size_t length);
void tabFree(dbj_tlsf_pool *pool, void *block);

#endif
