#ifndef NETWORK_H
#define NETWORK_H

#include <dbj_result.h>

#include <stdatomic.h>

/* a bare char* return can't be pasted into an identifier, so it is
   given a name first, same reason dbj_tlsf_pool.h names dbj_tlsf_block. */
typedef char *ResolvedUrlPtr;
DBJ_MAKERESULT_DECL(ResolvedUrlPtr, ResolvedUrlPtr);

typedef enum : unsigned short
{
    RESOLVE_ERR_NONE = 0,
    RESOLVE_ERR_ALLOC_FAILED,
    RESOLVE_ERR_CURL_FAILED,
} ResolveUrlErrorCode;

void networkInit(void);
void networkShutdown(void);
ResolvedUrlPtrResult resolveURL(const char *base, const char *href);
/* Not converted to a result type: every failure path here (file not
   found, connection failure, non-200 status) already returns a
   rendered "failed to load" HTML page rather than signaling an error,
   by design, so it renders through the normal page pipeline instead of
   every caller having to special-case a fetch failure. nullptr remains
   only for the cancelled/invalid-input guard, which every caller
   already treats as a silent no-op. */
char *fetchUrlSync(const char *url, const atomic_bool *cancelled);

#endif
