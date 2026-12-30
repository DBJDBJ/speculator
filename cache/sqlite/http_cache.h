// http_cache.h -- metadata index for an HTTP(S) response cache. C23, SQLite.
//
// SQLite holds the metadata, plain files hold the bodies.
// This module does no networking and never reads or writes the contents of a
// body file; it does move and remove them, so that they match the index.
#pragma once

#include <stdint.h>

typedef struct http_cache http_cache; // opaque, safe to share between threads

typedef enum http_cache_status {
    HTTP_CACHE_ERROR = 0, // details were written to stderr
    HTTP_CACHE_OK,        // open, put: done
    HTTP_CACHE_HIT,       // get: metadata found
    HTTP_CACHE_MISS,      // get: no metadata, only body_path is set
} http_cache_status;

// What the caller stores. Strings may be nullptr. Times are Unix seconds.
typedef struct http_cache_meta {
    const char *etag;
    const char *mime_type;
    int64_t     mtime;      // Last-Modified
    int64_t     cache_time; // when the response was stored or revalidated
    int64_t     max_age;    // Cache-Control: max-age, in seconds
    int64_t     size;       // of the body, in bytes
} http_cache_meta;

// What the caller gets back. Release with http_cache_entry_free().
typedef struct http_cache_entry {
    char   *body_path; // set on HIT and on MISS; its directory exists
    char   *etag;      // may be nullptr
    char   *mime_type; // may be nullptr
    int64_t mtime;
    int64_t cache_time;
    int64_t max_age;
    int64_t size;
} http_cache_entry;

// Creates cache_dir (parents included) and cache_dir/db.sqlite when missing.
// On HTTP_CACHE_ERROR *out is nullptr.
[[nodiscard]] http_cache_status http_cache_open(const char *cache_dir, http_cache **out);

// nullptr is allowed. No other thread may be using the cache.
void http_cache_close(http_cache *cache);

// Overwrites *entry without freeing what it held before.
[[nodiscard]] http_cache_status http_cache_get(http_cache *cache, const char *uri,
                                               http_cache_entry *entry);

// Moves the finished file new_body to body_path (from http_cache_get) and
// inserts or replaces the metadata for uri, as one step. On HTTP_CACHE_ERROR
// new_body may still be there; removing it is up to the caller.
[[nodiscard]] http_cache_status http_cache_put(http_cache *cache, const char *uri,
                                               const http_cache_meta *meta,
                                               const char *new_body, const char *body_path);

// After "304 Not Modified". A negative max_age leaves the stored one as it is.
// Does nothing when etag is given and the stored one is another.
[[nodiscard]] http_cache_status http_cache_refresh(http_cache *cache, const char *uri, const char *etag,
                                                   int64_t cache_time, int64_t max_age);

[[nodiscard]] http_cache_status http_cache_remove(http_cache *cache, const char *uri);
[[nodiscard]] http_cache_status http_cache_clear(http_cache *cache);

// When the bodies together are larger than above, removes those with the oldest
// file time until they are not larger than down_to. *left is their size after.
[[nodiscard]] http_cache_status http_cache_shrink(http_cache *cache, int64_t above, int64_t down_to,
                                                  int64_t *left);

// Frees the strings and zeroes *entry. Safe on a zeroed entry.
void http_cache_entry_free(http_cache_entry *entry);
