#pragma once
/*
    2026DEC23       (c) dbj@dbj.org

    dbj_tlsf_pool.h -- a dbj_result-shaped wrapper around
    third_party/tlsf, one pool per caller-supplied block of memory.

        #define DBJ_MAKERESULT_IMPLEMENTATION   // in exactly one .c
        #include <dbj_tlsf_pool.h>

    Unlike dbj_arena.h's bump allocator, this one has a real free():
    TLSF (Two-Level Segregated Fit) is a segregated-free-list
    allocator with O(1) malloc/free/realloc and automatic coalescing.
    Where an arena fits "build it all, throw it all away at once",
    this fits allocations with independent, staggered lifetimes --
    the case a bump arena cannot serve.

    The caller owns the backing block (stack, static, or malloc'd) and
    its lifetime; this wrapper only ever points into it, the same
    ownership split dbj_arena.h uses -- dbj_tlsf_pool_destroy() tears
    down TLSF's own bookkeeping inside the block, it does not free the
    block itself.
*/
#include <dbj_required_compile_time.h>

#include <dbj_result.h>
#include <third_party/tlsf/tlsf.h>

#include <stddef.h>

typedef struct
{
    tlsf_t handle;
} dbj_tlsf_pool;

/* void * cannot be pasted into an identifier, so it is given a name
   first, same reason dbj_arena.h names dbj_arena_block. */
typedef void *dbj_tlsf_block;

DBJ_MAKERESULT(dbj_tlsf_block);

typedef dbj_tlsf_blockResult dbj_tlsf_result;

typedef enum : unsigned short
{
    DBJ_TLSF_ERR_NONE = 0,
    DBJ_TLSF_ERR_TOO_SMALL,
    DBJ_TLSF_ERR_EXHAUSTED,
} dbj_tlsf_result_type;

#define dbj_tlsf_result_type_of(result_) \
    ((dbj_tlsf_result_type)dbj_result_code(dbj_tlsf_block, (result_)))

#define dbj_tlsf_result_location(result_) \
    dbj_result_location(dbj_tlsf_block, (result_))

#define dbj_tlsf_result_message(result_) \
    dbj_result_message(dbj_tlsf_block, (result_))

#define dbj_tlsf_result_block(result_) ((result_).dbj_tlsf_block_OK.my_value)

#define dbj_tlsf_ptr(result_, type_) \
    ((type_ *)dbj_tlsf_result_block(result_))

/* block must be larger than tlsf_size() bytes -- TLSF's own
   bookkeeping lives at the front of it -- or this is a result, not a
   crash. On success pool->handle is ready to alloc/free from. */
[[nodiscard]] static inline dbj_tlsf_result dbj_tlsf_pool_create(dbj_tlsf_pool *pool, void *block, size_t bytes)
{
    if (bytes <= tlsf_size())
        return dbj_tlsf_block_make_err_coded(
            __func__, "block too small to hold even an empty pool",
            DBJ_TLSF_ERR_TOO_SMALL);

    pool->handle = tlsf_create_with_pool(block, bytes);
    return dbj_tlsf_block_make_ok(block);
}

/* O(1), same as tlsf_malloc. Exhaustion is an answer, not a crash --
   same reasoning as dbj_arena_alloc. */
[[nodiscard]] static inline dbj_tlsf_result dbj_tlsf_pool_alloc(dbj_tlsf_pool *pool, size_t bytes)
{
    void *block = tlsf_malloc(pool->handle, bytes);
    if (!block)
        return dbj_tlsf_block_make_err_coded(
            __func__, "pool exhausted: the request does not fit in what is left",
            DBJ_TLSF_ERR_EXHAUSTED);
    return dbj_tlsf_block_make_ok(block);
}

/* Unlike dbj_arena.h, individual blocks really can be freed one at a
   time, in any order -- this is the whole point of using TLSF instead
   of a bump arena for allocations with staggered lifetimes. */
static inline void dbj_tlsf_pool_free(dbj_tlsf_pool *pool, void *block)
{
    tlsf_free(pool->handle, block);
}

/* Tears down the pool's bookkeeping; the backing block itself is the
   caller's, same split as dbj_arena.h. */
static inline void dbj_tlsf_pool_destroy(dbj_tlsf_pool *pool)
{
    tlsf_destroy(pool->handle);
    pool->handle = nullptr;
}
