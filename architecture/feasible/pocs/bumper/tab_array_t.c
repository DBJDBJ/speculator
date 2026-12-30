#include "tab_array_t.h"

#include <stdckdint.h>

struct tab_array_t {
    bump_t *bump;
    tab_t *items;
    size_t count;
    size_t capacity;
};

constexpr size_t FIRST_CAPACITY = 8;

static tab_array_result_t ok(tab_t tab, size_t index)
{
    return (tab_array_result_t){ .delimiter = RESULT_OK, .ok = { .tab = tab, .index = index } };
}

static tab_array_result_t fail(tab_array_err code)
{
    return (tab_array_result_t){ .delimiter = RESULT_ERR, .err = { .code = code } };
}

static tab_array_err from_bump(bump_err code)
{
    return code == BUMP_NO_MEMORY ? TAB_ARRAY_NO_MEMORY : TAB_ARRAY_BAD_ARG;
}

tab_array_make_result_t tab_array_make(bump_t *bump)
{
    bump_result_t r = bump_alloc(bump, sizeof(tab_array_t), alignof(tab_array_t));
    if (r.delimiter == RESULT_ERR)
        return (tab_array_make_result_t){ .delimiter = RESULT_ERR,
                                          .err = { .code = from_bump(r.err.code) } };

    tab_array_t *self = r.ok.ptr;
    *self = (tab_array_t){ .bump = bump };
    return (tab_array_make_result_t){ .delimiter = RESULT_OK, .ok = { .array = self } };
}

tab_array_count_result_t tab_array_count(const tab_array_t *self)
{
    if (self == nullptr)
        return (tab_array_count_result_t){ .delimiter = RESULT_ERR,
                                           .err = { .code = TAB_ARRAY_BAD_ARG } };

    return (tab_array_count_result_t){ .delimiter = RESULT_OK, .ok = { .count = self->count } };
}

tab_array_result_t tab_array_push(tab_array_t *self, tab_t tab)
{
    if (self == nullptr) return fail(TAB_ARRAY_BAD_ARG);

    if (self->count == self->capacity) {
        size_t capacity = FIRST_CAPACITY, bytes;

        if (self->capacity != 0 && ckd_mul(&capacity, self->capacity, 2))
            return fail(TAB_ARRAY_NO_MEMORY);
        if (ckd_mul(&bytes, capacity, sizeof(tab_t)))
            return fail(TAB_ARRAY_NO_MEMORY);

        bump_result_t r = bump_grow(self->bump, self->items,
                                    self->capacity * sizeof(tab_t), bytes, alignof(tab_t));
        if (r.delimiter == RESULT_ERR) return fail(from_bump(r.err.code));

        self->items = r.ok.ptr;
        self->capacity = capacity;
    }

    size_t index = self->count++;
    self->items[index] = tab;
    return ok(tab, index);
}

tab_array_result_t tab_array_get(const tab_array_t *self, size_t index)
{
    if (self == nullptr) return fail(TAB_ARRAY_BAD_ARG);
    if (index >= self->count) return fail(TAB_ARRAY_OUT_OF_RANGE);

    return ok(self->items[index], index);
}

tab_array_result_t tab_array_set(tab_array_t *self, size_t index, tab_t tab)
{
    if (self == nullptr) return fail(TAB_ARRAY_BAD_ARG);
    if (index >= self->count) return fail(TAB_ARRAY_OUT_OF_RANGE);

    self->items[index] = tab;
    return ok(tab, index);
}
