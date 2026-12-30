#ifndef BUMP_T_H
#define BUMP_T_H

#include <stddef.h>

typedef enum result_tag : unsigned char { RESULT_OK, RESULT_ERR } result_tag;

typedef enum bump_err : unsigned char { BUMP_BAD_ARG, BUMP_NO_MEMORY } bump_err;

typedef struct bump_t bump_t;   /* opaque */

typedef struct {
    result_tag delimiter;
    union {
        struct { bump_t *bump; } ok;
        struct { bump_err code; } err;
    };
} bump_make_result_t;

typedef struct {
    result_tag delimiter;
    union {
        struct { void *ptr; size_t size; } ok;
        struct { bump_err code; } err;
    };
} bump_result_t;

/* bump_t.c built with BUMP_HEAP_BASED: memory must be nullptr, size is the usable size.
   Built without it: memory is the caller's block, aligned to max_align_t, size is its
   whole size; the bump_t header takes its first bytes. */
[[nodiscard]] bump_make_result_t bump_make(void *memory, size_t size);

/* align must be a power of two */
[[nodiscard]] bump_result_t bump_alloc(bump_t *self, size_t size, size_t align);

/* Last block grows in place. Any other block is copied; the old one is dead until reset. */
[[nodiscard]] bump_result_t bump_grow(bump_t *self, void *old, size_t old_size,
                                      size_t new_size, size_t align);

/* Invalidates everything allocated from this bump. ok: ptr is nullptr, size is the capacity */
bump_result_t bump_reset(bump_t *self);

/* Sets *self to nullptr, so a second call is harmless. ok: ptr is nullptr, size is 0.
   The caller's block, if used, is not freed. */
bump_result_t bump_free(bump_t **self);

#endif
