#pragma once
/*
    2026DEC24       (c) dbj@dbj.org

    dbj_arena.h -- a minimal bump-pointer arena over caller-supplied
    memory. Two operations only: allocate (bump) and reset (rewind).
    No individual frees -- by design.

    It exists to hand dbj_tlsf_pool.h one contiguous, aligned backing
    block at startup: the arena is TLSF's "pool", not a general-purpose
    allocator in its own right.
*/
#include <dbj_required_compile_time.h>

#include <stddef.h>
#include <stdint.h>

typedef struct
{
    uint8_t *base;
    size_t   capacity;
    size_t   offset;
    /* Peak offset ever reached -- the arena's own answer to "how much
       was actually demanded", independent of whatever sits on top of
       it (TLSF adds its own bookkeeping overhead on top of this). */
    size_t   high_water;
} dbj_arena;

static inline void dbj_arena_init(dbj_arena *arena, void *memory, size_t size)
{
    arena->base       = (uint8_t *)memory;
    arena->capacity   = size;
    arena->offset     = 0;
    arena->high_water = 0;
}

/* nullptr on exhaustion -- not a crash, same convention as
   dbj_tlsf_pool.h's own allocation failures. */
[[nodiscard]] static inline void *dbj_arena_alloc(dbj_arena *arena, size_t size, size_t align)
{
    if (align == 0)
        align = 1;

    size_t aligned = (arena->offset + (align - 1)) & ~(align - 1);
    if (aligned > arena->capacity || size > arena->capacity - aligned)
        return nullptr;

    void *block = arena->base + aligned;
    arena->offset = aligned + size;
    if (arena->offset > arena->high_water)
        arena->high_water = arena->offset;
    return block;
}

static inline void dbj_arena_reset(dbj_arena *arena)
{
    arena->offset = 0;
}

static inline size_t dbj_arena_remaining(const dbj_arena *arena)
{
    return arena->capacity - arena->offset;
}
