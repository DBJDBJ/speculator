#pragma once

#include <cache.h>

#include <SDL2/SDL.h>

typedef struct tab_load tab_load;
typedef struct picture_load picture_load;
typedef struct font_face_load font_face_load;

/* What this tab currently knows about its own page -- not a fact about the
   tab itself (a tab is a GUI element: title, favicon, history, bookmark
   flag), but about the page_t it refers to by tab_t::pageIndex below: no
   page reserved yet, one reserved and being built in the background (not
   yet safe to read), or a complete page reachable through pageIndex.
   Still a tab_t field, not a page_t one, on purpose: pageIndex itself
   stays -1 until the page is fully built (see finish_tab_load(), tabs.c),
   so nothing ever reads a page_t through a tab before it is ready --
   that late publish is the actual cross-thread guard; this enum only
   names what it is guarding. Moving this onto page_t itself, with its
   own atomic state and an earlier pageIndex publish, is a real next step,
   not done here -- see architecture/feasible/application/
   application_structure/application_structure.md. */
typedef enum : unsigned char{
    PAGE_NONE,    /* no page reserved; src, if any, hasn't started loading */
    PAGE_LOADING, /* a page is reserved and being built on a background thread */
    PAGE_READY    /* pageIndex points at a complete, readable page */
} page_state_t;

typedef struct tab_t{
    page_state_t pageState;
    cache_reason_t reason; /* what the user did to get to src; for all that the page needs */
    tab_load *load;
    picture_load *pictures; /* those still to come; nullptr when none are */
    font_face_load *fontFaceLoad; /* the @font-face fetch still in flight; nullptr when none is */
    char* src;
    SDL_Texture *titleTexture;
    SDL_Texture *logoTexture;
    int pageIndex; /* index into app_t::pages (browser/page.h's page_array_t),
                       or -1 until this tab's load finishes -- see page_of()
                       (browser/app_t.h) */
    char** backStack;
    int backCount;
    int backCap;
    char** forwardStack;
    int forwardCount;
    int forwardCap;
    bool bookmarked;
    bool free; /* true: this array slot holds no tab -- see tab_array_t below */
} tab_t;

/* Contiguous storage for every open tab -- see
   architecture/feasible/application/application_structure/application_structure.md.
   Owned by app_t (browser/app_t.h) as a plain field; allocated once, at max_tabs
   slots (DBJ_CALLOC, dbj_config.h), the first time tab_array_get_next_free() is
   called, and never grown again. Closing a tab marks its slot tab_t::free instead
   of shifting the rest down; items[0..count) may hold a mix of live and freed
   slots, items[count..capacity) are never-yet-used. */
typedef struct
{
    tab_t *items;
    int count;
    int capacity;
} tab_array_t;

/* The next free slot in array, reusing a closed tab's slot before using a
   never-yet-used one; its pageIndex comes back -1 ("no page yet") either
   way. nullptr once max_tabs slots are all in use, or if the one-time
   allocation itself fails (logged here, since nothing about *why* it
   failed belongs to a caller). */
[[nodiscard]] tab_t *tab_array_get_next_free(tab_array_t *array);

/* Frees the slot at index: releases its tab_t's resources (tab_release())
   and marks it free for tab_array_get_next_free to reuse. Logs and does
   nothing else if the slot is already free -- closing the same tab twice
   is a caller bug worth seeing, not silently tolerating. */
void tab_array_remove(tab_array_t *array, int index);

extern tab_t *hovered_close_tab;
extern int tab_offset;

void clear_tabs(void);
/* Once per wake of the main loop, before drawing: the only place that moves
   loads along -- architecture/feasible/application/application_structure/
   application_structure.md. Takes in what finished, takes back what was
   cancelled, then starts every tab still PAGE_NONE. Drawing never
   starts a load. */
void update_tab_loads(void);
void navigate_tab(tab_t *tab, char *url);
void go_back_tab(tab_t *tab);
void go_forward_tab(tab_t *tab);
void reload_tab(tab_t *tab);

/* Releases everything tab owns (page, history, textures, in-flight load) --
   called only by tab_array_remove (above), which also marks the array
   slot free; call tab_bar_close() (browser/tabbar.h) to close a tab,
   never this directly. */
void tab_release(tab_t *tab);

/* Builds tab's title/logo textures and src, and leaves it PAGE_NONE
   with no page: update_tab_loads gives it one -- called only by
   tab_bar_add (browser/tabbar.h), right after it hands back a free slot.
   false on any failure (nothing left half-built needs freeing: on failure
   tab is still free of everything but what succeeded before the failing
   step, and the caller's tab_array_remove releases that). */
[[nodiscard]] bool fill_new_tab(tab_t *tab, const char *title, const char *logoSrc);

/* The on-screen width this tab's box should occupy in the tab bar: just
   enough for its favicon, close button and however much of its title fits,
   clamped to TAB_WIDTH. Shared by src/renderer/tab_bar.c (drawing) and
   src/browser/events.c (hit-testing) so both agree on where each tab sits. */
[[nodiscard]] int tab_width(const tab_t *tab);
