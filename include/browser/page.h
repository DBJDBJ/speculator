#pragma once

#include "html/layout.h"
#include "html/parser.h" /* serialized_html_ptr_result -- page_t::serialize's return type */

#include <stdatomic.h>

typedef struct dom_node dom_node;
typedef struct css_rule css_rule;
typedef struct css_media css_media;
typedef struct css_font_face css_font_face;
typedef struct css_style_node css_style_node;

/* One loaded document -- architecture/feasible/application/application_structure/application_structure.md.
   Lives by value in a slot of page_array_t (below), itself a field of app_t
   (browser/app_t.h); a tab reaches its page by index (tab_t::pageIndex), not
   by pointer -- see page_at(). page_array_t is allocated once, at max_tabs
   slots, and never grown again, so a page_t's address never changes for the
   whole run once that one allocation has happened: safe for anything that
   points into a page_t's own storage (e.g. css_font_cache's fixed-size
   entries, include/css/parser.h), and safe for create_dom to build directly
   into a reserved slot with no later copy (src/browser/tabs.c's start_tab_load/
   finish_tab_load). Every module that reads a page's fields or calls one of
   its operations includes this header directly.

   Data fields are read and written directly, same as any other plain struct (Data >
   Domain). The function pointers below are its operations -- wired once, by
   page_init(), and never reassigned; reach them as page->fit(page), not by
   calling fit_page() directly, even though fit_page is what is actually
   wired in (CLAUDE.md's "Function pointers are not OOP": one implementation each,
   assigned once). */
typedef struct page_t
{
    char *source; /* the text of the page, which DOM points into */
    dom_node *DOM;
    css_rule *CSOM;
    css_media *media;        /* the conditions of rules in CSOM */
    css_font_face *fontFaces; /* this page's own @font-face rules */
    css_style_node *stylenodes;
    int fittedWidth; /* the window size the page is styled and laid out for */
    int fittedHeight;
    layout_node *LAYOUT;
    layout_node *layoutAllocations;
    css_font_cache fontCache; /* fontconfig matches for this page's font-family values --
                            architecture/feasible/application/fonts_solution/fonts_solution.md */
    int scrollY;
    int MAXHEIGHT;
    SDL_Surface *titleSurface; /* this page's own <title>, rendered; consumed once into
                            the tab's titleTexture, then freed and renulled -- see tab_bar.c */
    const dom_node *hoveredLink; /* the <a href> under the mouse, or nullptr */
    SDL_Rect hoveredRect;        /* the part of it under the mouse, on the screen */
    dom_node *hoveredDetails;    /* the <details> whose summary is under the mouse, or nullptr */
    bool free; /* true: this page_array_t slot holds no page -- see page_array_release */

    void (*destroy_contents)(struct page_t *self);
    void (*create_dom)(char *source, struct page_t *self, const char *src, cache_reason_t reason, const atomic_bool *cancelled);
    void (*fit)(struct page_t *self);
    void (*restyle)(struct page_t *self);
    serialized_html_ptr_result (*serialize)(const struct page_t *self);
    void (*build_topology)(struct page_t *self);   /* tree shape, from the DOM -- see layout.h */
    void (*compute_geometry)(struct page_t *self); /* x/y/w/h over that tree -- see layout.h */
    void (*toggle_details)(struct page_t *self, dom_node *details);
    void (*render)(layout_node *root, struct page_t *self);
    void (*render_background)(const struct page_t *self);
    bool (*scrollbar_rect)(const struct page_t *self, SDL_Rect *thumbOut);
    void (*draw_scrollbar)(const struct page_t *self);
} page_t;

/* Wires an already-allocated page_t's operations onto their implementations
   (parser.c, layout_tree.c, layout.c, serialize.c). Leaves the data fields as
   they are (zeroed, if the caller zeroed the memory first). Called once per
   slot by page_array_get_next_free(), never directly. */
void page_init(page_t *page);

/* Contiguous storage for every live page -- see page_t's own doc comment above.
   Owned by app_t (browser/app_t.h) as a plain field; allocated once, at
   max_tabs slots (DBJ_CALLOC, dbj_config.h), the first time
   page_array_get_next_free() is called, and never grown again. Reusing a
   closed page's slot works the same way tab_array_t's does: items[0..count)
   may hold a mix of live and freed slots, items[count..capacity) are
   never-yet-used. */
typedef struct
{
    page_t *items;
    int count;
    int capacity;
} page_array_t;

/* The next free slot's index in pages, reusing a closed page's slot before
   using a never-yet-used one; page_init()s whichever slot it hands out, so
   the result is always ready to use. -1 once max_tabs slots are all in use,
   or if the one-time allocation itself fails (logged here, since nothing
   about *why* it failed belongs to a caller). */
[[nodiscard]] int page_array_get_next_free(page_array_t *pages);

/* Frees the slot at index: runs its page_t's own teardown (destroy_contents)
   and marks it free for page_array_get_next_free to reuse. Logs and does
   nothing else if the slot is already free -- releasing the same page twice
   is a caller bug worth seeing, not silently tolerating. */
void page_array_release(page_array_t *pages, int index);

/* pages->items[index], or nullptr if index is negative (tab_t::pageIndex's
   sentinel for "no page yet") or otherwise out of range. */
[[nodiscard]] page_t *page_at(page_array_t *pages, int index);
