#pragma once

#include "browser/tabs.h"

#include <dbj_result.h>

/* The open-tab collection and which one is current. Plain data, and plain
   functions, not function pointers: there is exactly one tab_bar_t in the
   process (tab_bar_instance() below), so a function pointer field here
   would only ever point at a single, fixed destination -- it could be
   null if nobody had set it yet, and every call would pay for an
   indirect call through it for nothing a direct one doesn't already do,
   more cheaply and more safely. Each caller fetches the one instance
   once, with tab_bar_instance(), and passes it down explicitly as self --
   the same shape page_t's own functions already use (page_init(page_t*),
   fit_page(page_t*), ...).

   No mutex, on purpose, not by oversight: like page_t, a tab_bar_t is
   meant to be touched by the main thread only -- no background thread
   (the page loader, the picture or font-face threads) calls any of its
   operations today. Because this is a global reachable from anywhere,
   tab_bar_instance() checks this on every call in debug builds only (see
   its own doc comment below); a release build skips the check entirely,
   not just its consequence. */
typedef struct tab_bar_t
{
    tab_array_t tabs;
    int current; /* index into tabs.items, or -1 when no tab is current */
} tab_bar_t;

/* The one tab_bar_t in the process -- see this header's own doc comment
   on why its storage is a function-local static here, not a field on
   app_t. Debug builds only: fatal if ever reached from a thread other
   than the one that made the first call. */
[[nodiscard]] tab_bar_t *tab_bar_instance(void);

/* Adding a tab can fail -- no free slot, or its title/logo texture
   couldn't be built (fill_new_tab, browser/tabs.c; a missing logo file is
   one way that happens) -- so it reports which, instead of silently
   doing nothing: OK carries the new tab_t*, ERR carries why
   (r.err.{code,location,message}). */
DBJ_MAKERESULT_DECL(TabPtr, tab_t *);
typedef TabPtrResult tab_ptr_result_t;

enum : unsigned short
{
    TAB_BAR_ERR_NO_FREE_SLOT = DBJ_ERR_USER,
    TAB_BAR_ERR_FILL_FAILED,
};

[[nodiscard]] tab_ptr_result_t tab_bar_add(tab_bar_t *self, const char title[static 2], const char logo_src[static 1]);
void tab_bar_close(tab_bar_t *self, tab_t *tab);
[[nodiscard]] tab_t *tab_bar_current(tab_bar_t *self);
void tab_bar_set_current(tab_bar_t *self, tab_t *tab);
[[nodiscard]] tab_t *tab_bar_first(tab_bar_t *self);
[[nodiscard]] tab_t *tab_bar_last(tab_bar_t *self);
[[nodiscard]] tab_t *tab_bar_next(tab_bar_t *self, const tab_t *tab);
[[nodiscard]] tab_t *tab_bar_prev(tab_bar_t *self, const tab_t *tab);
[[nodiscard]] int tab_bar_max_offset(tab_bar_t *self);
void tab_bar_release(tab_bar_t *self); /* closes every tab and frees tabs.items */
