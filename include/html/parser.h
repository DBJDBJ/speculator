#pragma once

#include <stdatomic.h>
#include <dbj_result.h>

typedef struct tab_t tab_t;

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

void free_page(tab_t *tab);
/* Takes over source, allocated with DBJ_MALLOC: the tab keeps it as long as its DOM, whose
   text and attributes point into it. */
void create_dom(char *source, tab_t *tab, const atomic_bool *cancelled);
/* Lays out the page again if the window has another size than it was laid out for, and
   first styles it again if that changes the condition of an @media block. */
void fit_page(tab_t *tab);
/* Styles and lays out tab's whole page again from scratch -- what fit_page() does when an
   @media condition changes, also needed when an @font-face file arrives. */
void restyle_page(tab_t *tab);
[[nodiscard]] serialized_html_ptr_result serialize_parsed_html(const tab_t *tab);
