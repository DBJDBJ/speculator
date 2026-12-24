#include "utils/hashmap.h"
#include "utils/dbj_tab_pool.h"

#include <assert.h>
#include <stdio.h>
#include <strings.h>
#include <stdlib.h>

HashMapPtrResult createHashmap(dbj_tlsf_pool *pool)
{
    HashMap *hashmap = tabCalloc(pool, 1, sizeof(HashMap));
    if (!hashmap)
        return DBJ_RESULT_ERR(HashMapPtr, HASHMAP_ERR_ALLOC_FAILED, __func__, "pool alloc failed for HashMap");
    return DBJ_RESULT_OK(HashMapPtr, hashmap);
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
        return DBJ_RESULT_ERR(HashEntryPtr, HASHMAP_ERR_INVALID_ARGS, __func__, "null hashmap, key or value");
    int index = hashString(key) % HASHMAP_SIZE;
    HashEntry *entry = tabCalloc(pool, 1, sizeof(HashEntry));
    if (!entry)
        return DBJ_RESULT_ERR(HashEntryPtr, HASHMAP_ERR_ALLOC_FAILED, __func__, "pool alloc failed for HashEntry");
    entry->key = key;
    entry->value = value;

    entry->next = hashmap->entries[index];
    hashmap->entries[index] = entry;
    return DBJ_RESULT_OK(HashEntryPtr, entry);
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

