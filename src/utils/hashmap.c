#include "utils/hashmap.h"

#include <dbj_alloc.h>

#include <assert.h>
#include <stdio.h>
#include <strings.h>
#include <stdlib.h>
#include <SDL2/SDL_stdinc.h>

hash_map_ptr_result create_hash_map(void)
{
    hash_map *hashmap = DBJ_CALLOC(1, sizeof(hash_map));
    if (!hashmap)
        return DBJ_RESULT_FATAL(HashMapPtr, HASHMAP_ERR_ALLOC_FAILED, __func__, "calloc failed for hash_map");
    return DBJ_RESULT_OK(HashMapPtr, hashmap);
}

uint64_t hash_string(const char *str)
{
    uint64_t hash = 14695981039346656037ULL;

    while (*str)
    {
        hash ^= (unsigned char)*str++;
        hash *= 1099511628211ULL;
    }

    return hash;
}

hash_entry_ptr_result insert_into_hash_map(hash_map *hashmap, char *key, char *value)
{
    if (!hashmap || !key || !value)
        return DBJ_RESULT_ERR(HashEntryPtr, HASHMAP_ERR_INVALID_ARGS, __func__, "null hashmap, key or value");
    int index = hash_string(key) % HASHMAP_SIZE;
    hash_entry *entry = DBJ_CALLOC(1, sizeof(hash_entry));
    if (!entry)
        return DBJ_RESULT_FATAL(HashEntryPtr, HASHMAP_ERR_ALLOC_FAILED, __func__, "calloc failed for hash_entry");
    entry->key = key;
    entry->value = value;

    entry->next = hashmap->entries[index];
    hashmap->entries[index] = entry;
    return DBJ_RESULT_OK(HashEntryPtr, entry);
}

char* get_from_hash_map(hash_map* hashmap, char* key){
    if (!hashmap)
        return nullptr;
    int index = hash_string(key) % HASHMAP_SIZE;
    hash_entry* entry = hashmap->entries[index];
    while (entry)
    {
        if(!strcasecmp(entry->key, key)){
            return entry->value;
        }
        entry = entry->next;
    }

    return nullptr;
}

void free_hash_map(hash_map *hashmap)
{
    if (!hashmap)
        return;

    for (size_t index = 0; index < HASHMAP_SIZE; index++)
    {
        hash_entry *entry = hashmap->entries[index];
        while (entry)
        {
            hash_entry *next = entry->next;
            SDL_free(entry->key);
            SDL_free(entry->value);
            DBJ_FREE(entry);
            entry = next;
        }
    }
    DBJ_FREE(hashmap);
}
