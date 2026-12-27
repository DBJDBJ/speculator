#pragma once
#include <stddef.h>
#include <string.h>

#include "CSS/parser.h"        /* Styles */
#include "HTML/html_element.h" /* HtmlElement, htmlElementFromName() */

/* ---------- dbj_str_slice: still a placeholder ----------
   corelib/dbj_str_slice.h has the real one -- a different shape
   (char *data; ptrdiff_t len;) to every .ptr/.len use below, so
   swapping it in touches this whole file, not just its declaration.
   That is its own step; see
   architecture/feasible/to_dom_direct/the_plan.md. */

typedef struct { const char *ptr; size_t len; } dbj_str_slice;

static inline dbj_str_slice slice_make(size_t len, const char ptr[static len]) { return (dbj_str_slice){ ptr, len }; }
static inline const char   *slice_ptr(dbj_str_slice s) { return s.ptr; }
static inline size_t        slice_len(dbj_str_slice s) { return s.len; }

/* Called when the tag name is known but its attributes are not: only pick the tag here,
   load images after the parse. The name is as written, <DIV> or <div>: ignore case.
   htmlElementFromName() wants a NUL-terminated string; name is a slice into the
   source text, so it is copied into a small stack buffer first. Anything longer
   than that buffer is already longer than every name in htmlElementFromName()'s
   own table (10 bytes, "blockquote"), so truncating it still matches nothing and
   correctly comes back HTML_ELEMENT_UNKNOWN. */
static inline HtmlElement html_element_make(dbj_str_slice name) {
    char buf[32] = {0};
    size_t copy_len = name.len < sizeof(buf) - 1 ? name.len : sizeof(buf) - 1;
    memcpy(buf, name.ptr, copy_len);
    Html_element_return_t result = htmlElementFromName(buf);
    return DBJ_RESULT_IS_OK(result) ? result.ok.my_value : (HtmlElement){ .enum_ = HTML_ELEMENT_UNKNOWN };
}
/* HtmlElement owns no heap memory yet: its img/svg payload is filled in, and freed,
   only once a later step loads image data -- see dom_parse.c's own
   "AFTER THE PARSE, IN THIS ORDER" note. */
static inline void html_element_free(HtmlElement *e) { (void)e; }

/* ---------- DOM ----------
   Slices point into the HTML source text unless 'owned' is set.
   To change a text or value: free(owned), then point both owned and the slice to the
   new heap string. dom_free() releases it. */

typedef enum : unsigned char { DOM_ELEMENT, DOM_TEXT } dom_kind;

typedef struct dom_attr dom_attr;
struct dom_attr {
    dbj_str_slice name, value;
    char         *owned;              /* decoded value, or nullptr */
    dom_attr     *next;
};

typedef struct dom_node dom_node;
struct dom_node {
    dom_kind  kind;
    dom_node *parent, *first, *last, *prev, *next;
    Styles    style;                  /* text nodes inherit one too */
    /* Check 'kind' before touching the union: element.name of a text node is garbage.
       A union is as big as its biggest member, so every text node pays for HtmlElement.
       Keep that one small: a pointer to the image data, not the data itself. */
    union {
        struct {                      /* DOM_ELEMENT */
            HtmlElement   html;       /* which tag, plus image data for img and svg */
            dbj_str_slice name;
            dom_attr     *attrs;
        } element;
        struct {                      /* DOM_TEXT */
            dbj_str_slice content;
            char         *owned;      /* decoded text, or nullptr */
        } text;
    };
};