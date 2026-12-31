#pragma once

#include "browser/tabs.h"

/* The open-tab collection and which one is current -- no tab function lives
   on app_t (browser/app_t.h) at all; every tab operation is reached from
   here instead, through tab_bar_instance().

   There is exactly one tab_bar_t and it needs no runtime setup (no renderer,
   no texture, nothing only known once the program starts) -- its storage is
   a function-local static inside tab_bar_instance() itself (src/browser/
   tabbar.c), the same "only a factory method" shape app_instance() already
   uses, just at function scope instead of file scope. No app_t field, no
   init() call from main(), nothing to register: the struct exists the first
   time anything asks for it.

   No mutex, on purpose, not by oversight: like page_t (browser/page.h), a
   tab_bar_t is meant to be touched by the main thread only -- no background
   thread (the page loader, the picture or font-face threads) calls any of
   its operations today. Because this is a global reachable from anywhere,
   tab_bar_instance() checks this on every call in debug builds (see this
   header's own doc comment on tab_bar_instance() for what "checks" means in
   a release build). If that check ever fires, the fix is a real mutex here,
   not silencing it.

   Data fields are read and written directly (Data > Domain). The function
   pointers are its operations, assigned once in tab_bar_instance()'s own
   static initializer and never reassigned -- reach them as
   tab_bar_instance()->add_tab(...), not by calling tab_bar_add_tab()
   directly (CLAUDE.md's "Function pointers are not OOP"). None take a self
   parameter: with exactly one tab_bar_t in the process, each reaches it
   itself through tab_bar_instance(). */
typedef struct tab_bar_t
{
    tab_array_t tabs;
    int current; /* index into tabs.items, or -1 when no tab is current */

    void (*add_tab)(const char *title, const char *logoSrc);
    void (*close_tab)(tab_t *tab);
    tab_t *(*current_tab)(void);
    void (*set_current_tab)(tab_t *tab);
    tab_t *(*first_tab)(void);
    tab_t *(*last_tab)(void);
    tab_t *(*next_tab)(const tab_t *tab);
    tab_t *(*prev_tab)(const tab_t *tab);
    int (*max_tab_offset)(void);
    void (*release)(void); /* closes every tab and frees tabs.items */
} tab_bar_t;

/* The one tab_bar_t in the process. Debug builds only: fatal (see this
   header's own doc comment) if ever reached from a thread other than the
   one that made the first call -- release builds skip the check entirely,
   not just its consequence. */
[[nodiscard]] tab_bar_t *tab_bar_instance(void);

/* Thin forwarding wrappers: the only tab API the rest of the codebase
   calls. Each just reaches through tab_bar_instance()'s own function
   pointers -- no tab function is declared on app_t. */
static inline void add_tab(const char *title, const char *logoSrc)
{
    tab_bar_instance()->add_tab(title, logoSrc);
}
static inline void close_tab(tab_t *tab)
{
    tab_bar_instance()->close_tab(tab);
}
[[nodiscard]] static inline tab_t *current_tab(void)
{
    return tab_bar_instance()->current_tab();
}
static inline void set_current_tab(tab_t *tab)
{
    tab_bar_instance()->set_current_tab(tab);
}
[[nodiscard]] static inline tab_t *first_tab(void)
{
    return tab_bar_instance()->first_tab();
}
[[nodiscard]] static inline tab_t *last_tab(void)
{
    return tab_bar_instance()->last_tab();
}
[[nodiscard]] static inline tab_t *next_tab(const tab_t *tab)
{
    return tab_bar_instance()->next_tab(tab);
}
[[nodiscard]] static inline tab_t *prev_tab(const tab_t *tab)
{
    return tab_bar_instance()->prev_tab(tab);
}
[[nodiscard]] static inline int max_tab_offset(void)
{
    return tab_bar_instance()->max_tab_offset();
}
