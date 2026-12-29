#pragma once

#define HASHMAP_SIZE 200

#include <dbj_result.h>

#include <stdio.h>
#include <stdint.h>

typedef struct hash_entry
{
    char *key;
    char *value;
    struct hash_entry *next;
} hash_entry;

typedef struct
{
    hash_entry *entries[HASHMAP_SIZE];
} hash_map;

/* void* and a bare struct pointer can't be pasted into an identifier,
   so each gets a name first. */
typedef hash_map *hash_map_ptr;
DBJ_MAKERESULT_DECL(HashMapPtr, hash_map_ptr);
typedef HashMapPtrResult hash_map_ptr_result; /* OK: r.ok.my_value. ERR: r.err.{code,location,message} */

typedef hash_entry *hash_entry_ptr;
DBJ_MAKERESULT_DECL(HashEntryPtr, hash_entry_ptr);
typedef HashEntryPtrResult hash_entry_ptr_result; /* OK: r.ok.my_value. ERR: r.err.{code,location,message} */

typedef enum : unsigned short
{
    HASHMAP_ERR_NONE = 0,
    HASHMAP_ERR_ALLOC_FAILED,
    HASHMAP_ERR_INVALID_ARGS,
} hash_map_error;

[[nodiscard]] hash_map_ptr_result create_hash_map(void);
[[nodiscard]] uint64_t hash_string(const char *str);
[[nodiscard]] hash_entry_ptr_result insert_into_hash_map(hash_map *hashmap, char *key, char *value);
void free_hash_map(hash_map *hashmap);
[[nodiscard]] char* get_from_hash_map(hash_map* hashmap, char* key);
