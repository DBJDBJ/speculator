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
   Heap-allocated once per navigation (page_create()), owned by exactly one pointer:
   tab_t::page (browser/tabs.h, which only forward-declares page_t -- a tab knows it
   has one, not what is in it). Every module that reads a page's fields or calls one
   of its operations includes this header directly.

   Data fields are read and written directly, same as any other plain struct (Data >
   Domain). The function pointers below are its operations -- wired once, by
   page_init()/page_create(), and never reassigned; reach them as page->fit(page),
   not by calling fit_page() directly, even though fit_page is what is actually
   wired in (CLAUDE.md's ops-table note: a fixed, single-implementation table of
   function pointers is not OOP). */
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

    void (*destroy_contents)(struct page_t *self);
    void (*create_dom)(char *source, struct page_t *self, const char *src, const atomic_bool *cancelled);
    void (*fit)(struct page_t *self);
    void (*restyle)(struct page_t *self);
    serialized_html_ptr_result (*serialize)(const struct page_t *self);
    void (*build_layout)(struct page_t *self);
    void (*layout)(struct page_t *self);
    void (*toggle_details)(struct page_t *self, dom_node *details);
    void (*render)(layout_node *root, struct page_t *self);
    void (*render_background)(const struct page_t *self);
    bool (*scrollbar_rect)(const struct page_t *self, SDL_Rect *thumbOut);
    void (*draw_scrollbar)(const struct page_t *self);
} page_t;

/* Wires an already-allocated page_t's operations onto their implementations
   (parser.c, layout_tree.c, layout.c, serialize.c) -- used by page_create(),
   and directly on tab_load's embedded page_t (src/browser/tabs.c), which has
   no separate allocation of its own to create. Leaves the data fields as
   they are (zeroed, if the caller zeroed the memory first). */
void page_init(page_t *page);

/* Allocates a page_t (zeroed) and wires it via page_init(). nullptr on OOM. */
[[nodiscard]] page_t *page_create(void);
