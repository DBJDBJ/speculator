#ifndef HASHMAP_H
#define HASHMAP_H

#define HASHMAP_SIZE 200

#include <dbj_result.h>

#include <stdio.h>
#include <stdint.h>

typedef struct HashEntry
{
    char *key;
    char *value;
    struct HashEntry *next;
} HashEntry;

typedef struct
{
    HashEntry *entries[HASHMAP_SIZE];
} HashMap;

/* void* and a bare struct pointer can't be pasted into an identifier,
   so each gets a name first, same reason dbj_tlsf_pool.h names
   dbj_tlsf_block. */
typedef HashMap *HashMapPtr;
DBJ_MAKERESULT_DECL(HashMapPtr, HashMapPtr);

typedef HashEntry *HashEntryPtr;
DBJ_MAKERESULT_DECL(HashEntryPtr, HashEntryPtr);

typedef enum : unsigned short
{
    HASHMAP_ERR_NONE = 0,
    HASHMAP_ERR_ALLOC_FAILED,
    HASHMAP_ERR_INVALID_ARGS,
} HashMapErrorCode;

HashMapPtrResult createHashmap(void);
uint64_t hashString(const char *str);
HashEntryPtrResult insertIntoHashmap(HashMap *hashmap, char *key, char *value);
void freeHashmap(HashMap *hashmap);
char* getFromHashmap(HashMap* hashmap, char* key);

#endif
