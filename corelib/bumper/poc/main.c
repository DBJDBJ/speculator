#include "../bump_t.h"
#include "tab_array_t.h"

#include <stdio.h>
#include <stdlib.h>

static int run(bump_t *bump)
{
    tab_array_make_result_t made = tab_array_make(bump);
    if (made.delimiter == RESULT_ERR) return EXIT_FAILURE;

    tab_array_t *tabs = made.ok.array;

    for (int id = 0; id < 20; ++id)
        if (tab_array_push(tabs, (tab_t){ .id = id }).delimiter == RESULT_ERR)
            return EXIT_FAILURE;

    if (tab_array_set(tabs, 3, (tab_t){ .id = 333 }).delimiter == RESULT_ERR)
        return EXIT_FAILURE;

    tab_array_count_result_t n = tab_array_count(tabs);
    if (n.delimiter == RESULT_ERR) return EXIT_FAILURE;

    for (size_t i = 0; i < n.ok.count; ++i) {
        tab_array_result_t r = tab_array_get(tabs, i);
        if (r.delimiter == RESULT_ERR) return EXIT_FAILURE;
        printf("tab %zu: id %d\n", r.ok.index, r.ok.tab.id);
    }

    tab_array_result_t miss = tab_array_get(tabs, n.ok.count);
    if (miss.delimiter == RESULT_ERR && miss.err.code == TAB_ARRAY_OUT_OF_RANGE)
        puts("out of range, as expected");

    return EXIT_SUCCESS;
}

int main(void)
{
    /* Stack, not heap: this is the storage the bump allocates out of --
       see bump_t.h's bump_make for the BUMP_HEAP_BASED alternative. */
    alignas(max_align_t) unsigned char storage[64 * 1024];

    bump_make_result_t made = bump_make(storage, sizeof storage);
    if (made.delimiter == RESULT_ERR) return EXIT_FAILURE;

    bump_t *bump = made.ok.bump;
    int status = run(bump);

    bump_free(&bump);
    return status;
}
