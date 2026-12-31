#pragma once

#include "browser/tabs.h"
#include "browser/page.h"

/* The one and only host of the page storage (page_array_t, browser/page.h)
   -- see architecture/feasible/application/application_structure/
   application_structure.md. Plain zero-initialized static storage: pages
   starts empty, page_array_t's own allocation is lazy (see
   page_array_get_next_free). No mutex: page_array_t's bookkeeping already
   has its own lock-free rule (see page_of() below). Never declare another
   app_t -- reach the one that exists through app_instance().

   No tab function, and no tab_bar_t, lives here: every tab operation
   (tab_bar_add(), tab_bar_current(), tab_bar_first(), ...) is declared in
   browser/tabbar.h instead, taking the one tab_bar_t (tab_bar_instance(),
   which owns its own storage and needs nothing from app_t) as self.

   Data fields are plain data (Data > Domain), read and written directly. */
typedef struct app_t
{
    page_array_t pages;
} app_t;

[[nodiscard]] app_t *app_instance(void);

/* tab's own page, reached through app_instance()'s page_array_t by
   tab->pageIndex -- nullptr if tab has none yet (pageIndex still -1). Not
   locked: page_array_t's own bookkeeping (count, capacity, items) only ever
   changes on the main thread (tab_array_t's same discipline), so reading it
   here needs no lock; the page_t a given index names is never touched by
   two threads for the same slot at once (see start_tab_load/finish_tab_load,
   browser/tabs.c). */
[[nodiscard]] static inline page_t *page_of(const tab_t *tab)
{
    return page_at(&app_instance()->pages, tab->pageIndex);
}
