#include "utils/hashmap.h"
#include "utils/dbj_tab_pool.h"

#include <assert.h>
#include <stdio.h>
#include <strings.h>
#include <stdlib.h>

/* Explicit DBJ_MAKERESULT_IMPL, not the DBJ_MAKERESULT_IMPLEMENTATION
   flag: this file transitively pulls in other headers that also
   declare (but do not implement) their own result types, and that
   flag's effect is fixed for the whole translation unit the first
   time <dbj_result.h> is entered -- it would implement every result
   type visible here, not just this file's own, and collide at link
   time with their real owners. */
DBJ_MAKERESULT_IMPL(HashMapPtr);
DBJ_MAKERESULT_IMPL(HashEntryPtr);

HashMapPtrResult createHashmap(dbj_tlsf_pool *pool)
{
    HashMap *hashmap = tabCalloc(pool, 1, sizeof(HashMap));
    if (!hashmap)
        return HashMapPtr_make_err_coded(__func__, "pool alloc failed for HashMap", HASHMAP_ERR_ALLOC_FAILED);
    return HashMapPtr_make_ok(hashmap);
}

uint64_t hashString(const char *str)
{
    uint64_t hash = 14695981039346656037ULL;

    while (*str)
    {
        hash ^= (unsigned char)*str++;
        hash *= 1099511628211ULL;
    }

    return hash;
}

HashEntryPtrResult insertIntoHashmap(HashMap *hashmap, dbj_tlsf_pool *pool, char *key, char *value)
{
    if (!hashmap || !key || !value)
        return HashEntryPtr_make_err_coded(__func__, "null hashmap, key or value", HASHMAP_ERR_INVALID_ARGS);
    int index = hashString(key) % HASHMAP_SIZE;
    HashEntry *entry = tabCalloc(pool, 1, sizeof(HashEntry));
    if (!entry)
        return HashEntryPtr_make_err_coded(__func__, "pool alloc failed for HashEntry", HASHMAP_ERR_ALLOC_FAILED);
    entry->key = key;
    entry->value = value;

    entry->next = hashmap->entries[index];
    hashmap->entries[index] = entry;
    return HashEntryPtr_make_ok(entry);
}

char* getFromHashmap(HashMap* hashmap, char* key){
    if (!hashmap)
        return nullptr;
    int index = hashString(key) % HASHMAP_SIZE;
    HashEntry* entry = hashmap->entries[index];
    while (entry)
    {
        if(!strcasecmp(entry->key, key)){
            return entry->value;
        }
        entry = entry->next;
    }

    return nullptr;
}

