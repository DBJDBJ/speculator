// http_cache.h -- metadata index for an HTTP(S) response cache. C23, SQLite.
//
// SQLite holds the metadata, plain files hold the bodies.
// This module does no networking and never reads or writes a body file.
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
} http_cache_meta;

// What the caller gets back. Release with http_cache_entry_free().
typedef struct http_cache_entry {
    char   *body_path; // set on HIT and on MISS; its directory exists
    char   *etag;      // may be nullptr
    char   *mime_type; // may be nullptr
    int64_t mtime;
    int64_t cache_time;
    int64_t max_age;
} http_cache_entry;

// Creates cache_dir (parents included) and cache_dir/db.sqlite when missing.
// On HTTP_CACHE_ERROR *out is nullptr.
[[nodiscard]] http_cache_status http_cache_open(const char *cache_dir, http_cache **out);

// nullptr is allowed. No other thread may be using the cache.
void http_cache_close(http_cache *cache);

// Overwrites *entry without freeing what it held before.
[[nodiscard]] http_cache_status http_cache_get(http_cache *cache, const char *uri,
                                               http_cache_entry *entry);

// Inserts or replaces the metadata for uri.
[[nodiscard]] http_cache_status http_cache_put(http_cache *cache, const char *uri,
                                               const http_cache_meta *meta);

// Frees the strings and zeroes *entry. Safe on a zeroed entry.
void http_cache_entry_free(http_cache_entry *entry);
