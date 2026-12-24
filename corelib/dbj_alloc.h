#pragma once
/*
    2026DEC24       (c) dbj@dbj.org

    dbj_alloc.h -- the single point where this codebase names its heap
    traffic: DBJ_MALLOC, DBJ_CALLOC, DBJ_REALLOC, DBJ_FREE, DBJ_STRDUP,
    DBJ_STRNDUP. Call sites never spell out malloc/calloc/realloc/
    free/strdup/strndup directly, so what backs them can change
    without touching a single call site.

    Today they are plain aliases for the standard library. A later
    change swaps the bodies for a dbj_arena.h-backed dbj_tlsf_pool
    without any caller noticing.
*/
#include <stdlib.h>
#include <string.h>

#define DBJ_MALLOC(size_)         malloc(size_)
#define DBJ_CALLOC(count_, size_) calloc(count_, size_)
#define DBJ_REALLOC(ptr_, size_)  realloc(ptr_, size_)
#define DBJ_FREE(ptr_)            free(ptr_)
#define DBJ_STRDUP(str_)          strdup(str_)
#define DBJ_STRNDUP(str_, size_)  strndup(str_, size_)
