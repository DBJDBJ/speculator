#pragma once

#include "browser/tabs.h"

#include <pthread.h>

/* Contiguous, fixed-capacity storage for every open tab -- see
   architecture/feasible/application/application_structure/application_structure.md.
   items[0..capacity) is allocated once (capacity == max_tabs, dbj_config.h) and never
   moved or grown again, so a tab_t* handed out by app_t::add_tab stays valid
   for the rest of the run. Closing a tab marks its slot tab_t::free instead of
   shifting the rest down; items[0..count) may hold a mix of live and freed slots,
   items[count..capacity) are never-yet-used. */
typedef struct
{
    tab_t *items;
    int count;
    int capacity;
} tab_array_t;

/* The one and only host of the open-tab collection -- same AADR as above.
   A GCC constructor builds the single instance before main() runs: data
   zeroed, current = -1, lock initialized, every function pointer below
   wired up; a GCC destructor tears down its mutex after main() returns.
   Never declare another app_t -- reach the one that exists through
   app_instance().

   Data fields (tabs, current) are plain data (Data > Domain). The function
   pointers are its operations: each one locks app_t::lock for its
   call's duration, so it is safe to call from any thread. A fixed,
   single-implementation table of function pointers assigned once is not
   OOP -- see CLAUDE.md's ops-table note. */
typedef struct app_t
{
    tab_array_t tabs;
    int current; /* index into tabs.items, or -1 when no tab is current */
    pthread_mutex_t lock;

    void (*add_tab)(struct app_t *self, const char *title, const char *logoSrc);
    void (*close_tab)(struct app_t *self, tab_t *tab);
    tab_t *(*current_tab)(struct app_t *self);
    void (*set_current_tab)(struct app_t *self, tab_t *tab);
    tab_t *(*first_tab)(struct app_t *self);
    tab_t *(*last_tab)(struct app_t *self);
    tab_t *(*next_tab)(struct app_t *self, const tab_t *tab);
    tab_t *(*prev_tab)(struct app_t *self, const tab_t *tab);
    int (*max_tab_offset)(struct app_t *self);
} app_t;

[[nodiscard]] app_t *app_instance(void);

/* Thin forwarding wrappers, kept so the rest of the browser layer calls
   add_tab()/current_tab()/first_tab()/... exactly as before -- each one
   just reaches through app_instance()'s own function pointers. */
static inline void add_tab(const char *title, const char *logoSrc)
{
    app_instance()->add_tab(app_instance(), title, logoSrc);
}
static inline void close_tab(tab_t *tab)
{
    app_instance()->close_tab(app_instance(), tab);
}
[[nodiscard]] static inline tab_t *current_tab(void)
{
    return app_instance()->current_tab(app_instance());
}
static inline void set_current_tab(tab_t *tab)
{
    app_instance()->set_current_tab(app_instance(), tab);
}
[[nodiscard]] static inline tab_t *first_tab(void)
{
    return app_instance()->first_tab(app_instance());
}
[[nodiscard]] static inline tab_t *last_tab(void)
{
    return app_instance()->last_tab(app_instance());
}
[[nodiscard]] static inline tab_t *next_tab(const tab_t *tab)
{
    return app_instance()->next_tab(app_instance(), tab);
}
[[nodiscard]] static inline tab_t *prev_tab(const tab_t *tab)
{
    return app_instance()->prev_tab(app_instance(), tab);
}
[[nodiscard]] static inline int max_tab_offset(void)
{
    return app_instance()->max_tab_offset(app_instance());
}
