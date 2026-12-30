#ifndef TAB_ARRAY_T_H
#define TAB_ARRAY_T_H

#include "../bump_t.h"

/* placeholder: replace with your own tab_t */
typedef struct { int id; } tab_t;

typedef enum tab_array_err : unsigned char {
    TAB_ARRAY_BAD_ARG, TAB_ARRAY_NO_MEMORY, TAB_ARRAY_OUT_OF_RANGE
} tab_array_err;

typedef struct tab_array_t tab_array_t;   /* opaque, lives in the bump */

typedef struct {
    result_tag delimiter;
    union {
        struct { tab_array_t *array; } ok;
        struct { tab_array_err code; } err;
    };
} tab_array_make_result_t;

typedef struct {
    result_tag delimiter;
    union {
        struct { size_t count; } ok;
        struct { tab_array_err code; } err;
    };
} tab_array_count_result_t;

/* ok.tab is a copy, never a pointer into the array */
typedef struct {
    result_tag delimiter;
    union {
        struct { tab_t tab; size_t index; } ok;
        struct { tab_array_err code; } err;
    };
} tab_array_result_t;

/* No free: the array dies with bump_reset or bump_free */
[[nodiscard]] tab_array_make_result_t  tab_array_make(bump_t *bump);
[[nodiscard]] tab_array_count_result_t tab_array_count(const tab_array_t *self);
[[nodiscard]] tab_array_result_t       tab_array_push(tab_array_t *self, tab_t tab);
[[nodiscard]] tab_array_result_t       tab_array_get(const tab_array_t *self, size_t index);
[[nodiscard]] tab_array_result_t       tab_array_set(tab_array_t *self, size_t index, tab_t tab);

#endif
