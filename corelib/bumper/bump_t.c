#include "bump_t.h"

#include <stdckdint.h>
#include <stdint.h>
#include <string.h>

#ifdef BUMP_HEAP_BASED
#include <stdlib.h>
#endif

struct bump_t {
    size_t size;
    size_t used;
    alignas(max_align_t) unsigned char data[];
};

static bump_result_t ok(void *ptr, size_t size)
{
    return (bump_result_t){ .delimiter = RESULT_OK, .ok = { .ptr = ptr, .size = size } };
}

static bump_result_t fail(bump_err code)
{
    return (bump_result_t){ .delimiter = RESULT_ERR, .err = { .code = code } };
}

static bump_make_result_t make_fail(bump_err code)
{
    return (bump_make_result_t){ .delimiter = RESULT_ERR, .err = { .code = code } };
}

#ifdef BUMP_HEAP_BASED

bump_make_result_t bump_make(void *memory, size_t size)
{
    size_t bytes;

    if (memory != nullptr || size == 0) return make_fail(BUMP_BAD_ARG);
    if (ckd_add(&bytes, sizeof(bump_t), size)) return make_fail(BUMP_NO_MEMORY);

    bump_t *self = malloc(bytes);
    if (self == nullptr) return make_fail(BUMP_NO_MEMORY);

    self->size = size;
    self->used = 0;
    return (bump_make_result_t){ .delimiter = RESULT_OK, .ok = { .bump = self } };
}

#else   /* memory block provided by the caller */

bump_make_result_t bump_make(void *memory, size_t size)
{
    if (memory == nullptr || (uintptr_t)memory % alignof(bump_t) != 0)
        return make_fail(BUMP_BAD_ARG);
    if (size <= sizeof(bump_t)) return make_fail(BUMP_NO_MEMORY);

    bump_t *self = memory;
    self->size = size - sizeof(bump_t);
    self->used = 0;
    return (bump_make_result_t){ .delimiter = RESULT_OK, .ok = { .bump = self } };
}

#endif

bump_result_t bump_alloc(bump_t *self, size_t size, size_t align)
{
    if (self == nullptr || size == 0) return fail(BUMP_BAD_ARG);
    if (align == 0 || (align & (align - 1)) != 0) return fail(BUMP_BAD_ARG);

    size_t pad = -(uintptr_t)(self->data + self->used) & (align - 1);
    size_t start, end;

    if (ckd_add(&start, self->used, pad) || ckd_add(&end, start, size) || end > self->size)
        return fail(BUMP_NO_MEMORY);

    self->used = end;
    return ok(self->data + start, size);
}

bump_result_t bump_grow(bump_t *self, void *old, size_t old_size, size_t new_size, size_t align)
{
    if (old == nullptr) return bump_alloc(self, new_size, align);
    if (self == nullptr || new_size < old_size) return fail(BUMP_BAD_ARG);

    if ((unsigned char *)old + old_size == self->data + self->used) {
        size_t extra = new_size - old_size;
        if (extra > self->size - self->used) return fail(BUMP_NO_MEMORY);

        self->used += extra;
        return ok(old, new_size);
    }

    bump_result_t r = bump_alloc(self, new_size, align);
    if (r.delimiter == RESULT_OK) memcpy(r.ok.ptr, old, old_size);
    return r;
}

bump_result_t bump_reset(bump_t *self)
{
    if (self == nullptr) return fail(BUMP_BAD_ARG);

    self->used = 0;
    return ok(nullptr, self->size);
}

bump_result_t bump_free(bump_t **self)
{
    if (self == nullptr) return fail(BUMP_BAD_ARG);

#ifdef BUMP_HEAP_BASED
    free(*self);
#endif
    *self = nullptr;
    return ok(nullptr, 0);
}
