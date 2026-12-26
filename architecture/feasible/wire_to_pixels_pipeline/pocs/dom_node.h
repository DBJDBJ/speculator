#pragma once
#include <stddef.h>

/* ---------- PLACEHOLDERS: replace with your own types and functions ----------
   The parser touches your types only through the functions here, so nothing in
   dom_parse.c changes when you replace them. */

typedef struct { const char *ptr; size_t len; } dbj_str_slice;
typedef struct { int unused; } Styles;
typedef struct { int unused; } HtmlElement;

static inline dbj_str_slice slice_make(const char *ptr, size_t len) { return (dbj_str_slice){ ptr, len }; }
static inline const char   *slice_ptr(dbj_str_slice s) { return s.ptr; }
static inline size_t        slice_len(dbj_str_slice s) { return s.len; }

/* Called when the tag name is known but its attributes are not: only pick the tag here,
   load images after the parse. The name is as written, <DIV> or <div>: ignore case.
   html_element_free() must release whatever HtmlElement holds, image data included. */
static inline HtmlElement html_element_make(dbj_str_slice name) { (void)name; return (HtmlElement){}; }
static inline void        html_element_free(HtmlElement *e) { (void)e; }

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