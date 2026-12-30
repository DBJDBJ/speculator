#pragma once

#include <stdatomic.h>
#include <dbj_result.h>

typedef struct tab_t tab_t;
typedef struct page_t page_t;

/* a bare char* return can't be pasted into an identifier, so it is
   given a name first. */
typedef char *serialized_html_ptr;
DBJ_MAKERESULT_DECL(SerializedHtmlPtr, serialized_html_ptr);
typedef SerializedHtmlPtrResult serialized_html_ptr_result; /* OK: r.ok.my_value. ERR: r.err.{code,location,message} */

typedef enum : unsigned short
{
    SERIALIZE_ERR_NONE = 0,
    SERIALIZE_ERR_NULL_TAB,
    SERIALIZE_ERR_ALLOC_FAILED,
} serialize_error_code;

/* Frees a page_t's own contents (DOM, CSOM, layout tree, ...) in place,
   without freeing page itself -- for a page_t that is not heap-owned by a
   tab_t::page pointer, e.g. a tab_load's own staging page_t. */
void free_page_contents(page_t *page);
/* Frees tab->page's whole contents and the page_t block itself, then sets
   tab->page back to nullptr. A no-op if tab->page is already nullptr. */
void free_page(tab_t *tab);
/* Takes over source, allocated with DBJ_MALLOC: page keeps it as long as its DOM, whose
   text and attributes point into it. src is the page's own URL, used only to resolve
   relative links (stylesheets, resources) and to build an error page on failure -- not
   stored on page_t itself. */
void create_dom(char *source, page_t *page, const char *src, const atomic_bool *cancelled);
/* Lays out the page again if the window has another size than it was laid out for, and
   first styles it again if that changes the condition of an @media block. */
void fit_page(page_t *page);
/* Styles and lays out page from scratch -- what fit_page() does when an
   @media condition changes, also needed when an @font-face file arrives. */
void restyle_page(page_t *page);
[[nodiscard]] serialized_html_ptr_result serialize_parsed_html(const page_t *page);
