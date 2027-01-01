#pragma once

#include <cache.h>

#include <dbj_result.h>

#include <stdatomic.h>

/* a bare char* return can't be pasted into an identifier, so it is
   given a name first. */
typedef char *resolved_url_ptr;
DBJ_MAKERESULT_DECL(ResolvedUrlPtr, resolved_url_ptr);
typedef ResolvedUrlPtrResult resolved_url_ptr_result;

typedef enum : unsigned short
{
    RESOLVE_ERR_NONE = 0,
    RESOLVE_ERR_ALLOC_FAILED,
    RESOLVE_ERR_CURL_FAILED,
} resolve_url_error_code;

/* cacheMegabytes: the size limit of the cache; 0 for none. The cache is an
   optional extra: without it everything is downloaded. */
void network_init(int cacheMegabytes);
/* No thread may still be fetching. */
void network_shutdown(void);
typedef enum : unsigned char
{
    CACHE_EMPTIED,
    CACHE_NOT_IN_USE, /* switched off, or it could not be opened */
    CACHE_NOT_EMPTIED /* not all of it */
} empty_cache_outcome;

/* Drops every copy kept of what was downloaded. */
[[nodiscard]] empty_cache_outcome network_empty_cache(void);
/* To be called at the end of every thread that fetched something. */
void network_thread_end(void);
[[nodiscard]] resolved_url_ptr_result resolve_url(const char *base, const char *href);
/* Not converted to a result type: every failure path here (file not
   found, connection failure, non-200 status) already returns a
   rendered "failed to load" HTML page rather than signaling an error,
   by design, so it renders through the normal page pipeline instead of
   every caller having to special-case a fetch failure. nullptr remains
   only for the cancelled/invalid-input guard, which every caller
   already treats as a silent no-op.
   reason is what the user did to need this: it decides whether a copy
   from the cache will do. */
[[nodiscard]] char *fetch_url_sync(const char *url, cache_reason_t reason, const atomic_bool *cancelled);

/* A minimal "<html><body>Failed to load URL<br>DETAIL</body></html>" page,
   so a failure (network, or an HTML parse error) renders through the normal
   page pipeline instead of needing its own UI. Caller frees the result;
   nullptr only on allocation failure. */
[[nodiscard]] char *error_page(const char *url, const char *detail);

/* data/size of a resource fetched without assuming it is text: unlike
   fetch_url_sync's char*, size is the real byte count, not something a
   caller has to recover with strlen -- a binary resource (an image)
   can contain zero bytes before its real end. data is nullptr (size
   0) on any failure; there is no "failed to load" page to render
   here, since the caller is reading bytes, not a page. Caller frees
   data with DBJ_FREE. */
typedef struct
{
    char *data;
    size_t size;
} binary_fetch;

[[nodiscard]] binary_fetch fetch_url_sync_binary(const char *url, cache_reason_t reason, const atomic_bool *cancelled);

/* Takes over fetched.data, to be freed with DBJ_FREE; nullptr when there is none. */
typedef void fetch_arrived(void *context, int index, binary_fetch fetched);

/* Like fetch_url_sync_binary, for many files, several of them at the same time. Calls arrived
   on this same thread, exactly once for each index, in the order in which they arrive; also
   for those that failed or were cancelled. A url may be nullptr. Returns after the last one.
   A url whose first attempt comes back empty (no redirect, no 200) is tried again, once,
   before arrived is called for it; retries is bumped right before each such retry, so a
   caller on another thread can notice and report it -- nothing here may touch UI state
   directly. */
void fetch_urls(int count, const char *const urls[static count], cache_reason_t reason, const atomic_bool *cancelled,
                fetch_arrived *arrived, void *context, atomic_int *retries);
