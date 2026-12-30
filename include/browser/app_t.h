#pragma once

#include "browser/tabs.h"
#include "browser/page.h"

#include <pthread.h>

/* The one and only host of the open-tab collection (tab_array_t, browser/tabs.h)
   and the page storage behind it (page_array_t, browser/page.h) -- see
   architecture/feasible/application/application_structure/application_structure.md.
   A GCC constructor builds the single instance before main() runs: data
   zeroed, current = -1, lock initialized, every function pointer below
   wired up; a GCC destructor tears down its mutex after main() returns.
   Never declare another app_t -- reach the one that exists through
   app_instance().

   Data fields (tabs, pages, current) are plain data (Data > Domain). The function
   pointers are its operations: each one locks app_t::lock for its
   call's duration, so it is safe to call from any thread. Single-
   implementation function pointers, assigned once, are not OOP -- see
   CLAUDE.md's "Function pointers are not OOP". */
typedef struct app_t
{
    tab_array_t tabs;
    page_array_t pages;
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

/* tab's own page, reached through app_instance()'s page_array_t by
   tab->pageIndex -- nullptr if tab has none yet (pageIndex still -1). Not
   one of app_t's locked operations: page_array_t's own bookkeeping (count,
   capacity, items) only ever changes on the main thread (tab_array_t's
   same discipline), so reading it here needs no lock; the page_t a given
   index names is never touched by two threads for the same slot at once
   (see start_tab_load/finish_tab_load, browser/tabs.c). */
[[nodiscard]] static inline page_t *page_of(const tab_t *tab)
{
    return page_at(&app_instance()->pages, tab->pageIndex);
}
