#pragma once

#include <stddef.h>
#include <stdint.h>

/* The interface of the cache, and all the browser knows about it. What is
   behind it is a static library that can be replaced by another one with the
   same functions -- see
   architecture/feasible/application/cache_storage/cache_storage.md.
   Plain C only: nothing of SQLite, libcurl or SDL may appear here.
   All functions may be called from any thread, except cache_close(). */

typedef struct cache_t cache_t;

/* What the user did to need this address. */
typedef enum : unsigned char
{
    CACHE_VISIT,   /* followed a link, or typed it */
    CACHE_HISTORY, /* back or forward: any copy will do, whatever its age */
    CACHE_RELOAD   /* no copy will do unless the site confirms it */
} cache_reason_t;

typedef enum : unsigned char
{
    CACHE_NO_COPY,
    CACHE_GOOD,
    CACHE_MAY_BE_OLD
} cache_answer_t;

/* bytes[size] is always '\0', so text can be used as a C string. */
typedef struct
{
    unsigned char *bytes;
    size_t size;
} cache_copy_t;

typedef struct
{
    cache_answer_t tag;
    union
    {
        cache_copy_t good;
        struct
        {
            cache_copy_t copy;   /* valid if the site answers "not changed" */
            char *etag;          /* to send as If-None-Match; may be nullptr */
            char *last_modified; /* to send as If-Modified-Since; may be nullptr */
        } may_be_old; /* at least one of the two is there */
    };
} cache_found_t;

/* The site's response headers, as they came. nullptr for one it did not send. */
typedef struct
{
    const char *cache_control;
    const char *expires;
    const char *date;
    const char *age;
    const char *etag;
    const char *last_modified;
} cache_headers_t;

typedef enum : unsigned char
{
    CACHE_KEPT,
    CACHE_REFUSED, /* the site forbids it, or it is too large, or not from the web */
    CACHE_FAILED   /* disk full, or similar; the browser carries on without */
} cache_kept_t;

/* folder is created if it is missing. nullptr when the cache cannot be used. */
[[nodiscard]] cache_t *cache_open(const char *folder, int64_t limit_bytes);

/* nullptr is allowed. No other thread may still be using cache. */
void cache_close(cache_t *cache);

/* Give the answer back with cache_found_release(), whichever it is. */
[[nodiscard]] cache_found_t cache_find(cache_t *cache, const char *address, cache_reason_t reason);
void cache_found_release(cache_found_t *found);

/* Keeps a complete, successful response, in place of any earlier copy. */
[[nodiscard]] cache_kept_t cache_keep(cache_t *cache, const char *address, const cache_headers_t *headers,
                                      size_t size, const unsigned char bytes[static size]);

/* The site answered "not changed" (304): the copy counts as new again. */
void cache_not_changed(cache_t *cache, const char *address, const cache_headers_t *headers);

/* Keeps the copies within max_allowed_size bytes; to be called when the browser
   closes. When they are above it, those unused the longest are dropped, until
   there is some room again. */
constexpr int cache_prune_ok = 0;      /* done, there is room left */
constexpr int cache_prune_warning = 1; /* nothing dropped, but nearly full */
constexpr int cache_prune_error = 2;
[[nodiscard]] int cache_prune(cache_t *cache, size_t max_allowed_size);

/* Drops every copy. false when some could not be removed. */
[[nodiscard]] bool cache_empty(cache_t *cache);
