#pragma once
#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>            /* strncasecmp */

#include "css/parser.h"        /* css_styles, css_content_node */
#include "html/html_element.h" /* html_element, html_element_from_name() */

/* html/layout.h has text_word's real definition; a pointer member here needs no more
   than this forward declaration. src/html/dom_parse.c includes html/layout.h
   itself, for free_text(). */
typedef struct text_word text_word;

/* What the pictures of a text's words depend on. */
typedef struct
{
    css_font_family family;
    double weight, size, spacing; /* the last two in pixels */
    SDL_Color color;
} text_look;

/* ---------- dbj_str_slice: still a placeholder ----------
   corelib/dbj_str_slice.h has the real one -- a different shape
   (char *data; ptrdiff_t len;) to every .ptr/.len use below, so
   swapping it in touches this whole file, not just its declaration.
   That is its own step; see
   architecture/feasible/application/to_dom_direct/the_plan.md. */

typedef struct { const char *ptr; size_t len; } dbj_str_slice;

[[nodiscard]] static inline dbj_str_slice slice_make(size_t len, const char ptr[static len]) { return (dbj_str_slice){ ptr, len }; }
[[nodiscard]] static inline const char   *slice_ptr(dbj_str_slice s) { return s.ptr; }
[[nodiscard]] static inline size_t        slice_len(dbj_str_slice s) { return s.len; }

/* Case-insensitive: a slice against a literal, e.g. slice_is(node->element.name, "img"). */
[[nodiscard]] static inline bool slice_is(dbj_str_slice s, const char *what) {
    size_t len = strlen(what);
    return slice_len(s) == len && strncasecmp(slice_ptr(s), what, len) == 0;
}

/* Takes the next space-separated word off the front of rest; empty when none is left. */
[[nodiscard]] static inline dbj_str_slice slice_next_word(dbj_str_slice *rest) {
    const char *ptr = slice_ptr(*rest), *end = ptr + slice_len(*rest);
    while (ptr < end && isspace((unsigned char)*ptr)) ptr++;
    const char *start = ptr;
    while (ptr < end && !isspace((unsigned char)*ptr)) ptr++;
    *rest = slice_make((size_t)(end - ptr), ptr);
    return slice_make((size_t)(ptr - start), start);
}

/* Case-insensitive: is word one of the words in s? E.g. rel="preload stylesheet". */
[[nodiscard]] static inline bool slice_has_word(dbj_str_slice s, const char *word) {
    for (dbj_str_slice next = slice_next_word(&s); slice_len(next); next = slice_next_word(&s))
        if (slice_is(next, word)) return true;
    return false;
}

/* Called when the tag name is known but its attributes are not: only pick the tag here,
   load images after the parse. The name is as written, <DIV> or <div>: ignore case.
   html_element_from_name() wants a NUL-terminated string; name is a slice into the
   source text, so it is copied into a small stack buffer first. Anything longer
   than that buffer is already longer than every name in html_element_from_name()'s
   own table (10 bytes, "blockquote"), so truncating it still matches nothing and
   correctly comes back HTML_ELEMENT_UNKNOWN. */
[[nodiscard]] static inline html_element html_element_make(dbj_str_slice name) {
    char buf[32] = {0};
    size_t copy_len = name.len < sizeof(buf) - 1 ? name.len : sizeof(buf) - 1;
    memcpy(buf, name.ptr, copy_len);
    html_element_result result = html_element_from_name(buf);
    return DBJ_RESULT_IS_OK(result) ? result.ok.my_value : (html_element){ .enum_ = HTML_ELEMENT_UNKNOWN };
}
/* img and svg are the only kinds that come to hold a picture: src/browser/pictures.c and
   src/renderer/layout.c; canvas's payload is two
   plain ints, nothing to free. */
static inline void html_element_free(html_element *e) {
    if (e->enum_ == HTML_ELEMENT_IMG) {
        SDL_FreeSurface(e->img.surface);
        SDL_DestroyTexture(e->img.texture);
    } else if (e->enum_ == HTML_ELEMENT_SVG) {
        SDL_DestroyTexture(e->svg.texture);
    }
}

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

/* Case-insensitive lookup by literal name, e.g. dom_attr_find(node->element.attrs, "href").
   nullptr if no such attribute. attr->value may not be NUL-terminated (see dom_attr above);
   a caller needing a C string copies it first -- most callers only need value/len. */
[[nodiscard]] static inline const dom_attr *dom_attr_find(const dom_attr *attrs, const char *name) {
    for (const dom_attr *attr = attrs; attr; attr = attr->next)
        if (slice_is(attr->name, name)) return attr;
    return nullptr;
}

/* One "--name: value" a rule sets on an element. Both slices are borrowed, from the
   stylesheet text or the element's own style attribute. */
typedef struct css_custom_property css_custom_property;
struct css_custom_property {
    dbj_str_slice        name, value;
    css_custom_property *next;
};

typedef struct grid_track_list grid_track_list; /* css/grid.h */

typedef struct dom_node dom_node;
struct dom_node {
    dom_kind  kind;
    dom_node *parent, *first, *last, *prev, *next;
    css_styles    style;                  /* text nodes inherit one too */
    /* Check 'kind' before touching the union: element.name of a text node is garbage.
       A union is as big as its biggest member, so every text node pays for html_element.
       Keep that one small: a pointer to the image data, not the data itself. */
    union {
        struct {                      /* DOM_ELEMENT */
            html_element   html;       /* which tag, plus image data for img and svg */
            dbj_str_slice name;
            dom_attr     *attrs;
            /* This element's own raw source text, the opening '<' through its matching
               '>' inclusive of every descendant -- set once, by dom_parse(). Recovering
               e.g. an inline <svg>'s original markup for the image decoder is then just
               slice_ptr(outer)/slice_len(outer): no source-text cursor needed. */
            dbj_str_slice outer;
            /* CSS stage: matched stylesheet rule-text, in rule order, consumed by
               parse_style(). Each css_content_node's own ->content is borrowed from the
               stylesheet's own storage -- dom_free() frees only the list cells. */
            css_content_node  *styleContentNodes;
            /* The same for ::before and ::after. Matched, but not drawn yet:
               architecture/feasible/application/css_selectors/css_selectors.md. */
            css_content_node  *beforeContentNodes, *afterContentNodes;
            /* Set by this element's own rules only; its descendants look here too:
               architecture/feasible/application/css_values/css_values.md. */
            css_custom_property *customProperties;
            /* The sizes of columns and rows, for the few elements that set them. */
            grid_track_list *gridTracks;
            /* A ::before or ::after, not in the page source: made by the CSS stage
               when a rule gives it "content". Its text is its only child. */
            bool generated;
        } element;
        struct {                      /* DOM_TEXT */
            dbj_str_slice content;
            char         *owned;      /* decoded text, or nullptr */
            /* The inline-layout stage's own glyph run, built from content/owned once
               styles are known; nullptr until that stage runs. */
            text_word         *rendered;
            text_look      look;       /* that rendered was made with */
        } text;
    };
};

/* ---------- tree operations and parsing (src/html/dom_parse.c) ---------- */

void dom_append(dom_node *parent, dom_node *child);
/* Takes back what styling did to root's tree, so that it can be styled again. Rendered
   texts stay: drop_stale_texts() then frees those that changed. */
void dom_clear_styles(dom_node *root);
void dom_remove(dom_node *n);
const dom_node *dom_next(const dom_node *n, const dom_node *root, int *depth);
void dom_free(dom_node *root);

/* Writes c as UTF-8; returns how many bytes that took, 1 to 4. */
[[nodiscard]] size_t dom_put_utf8(char out[static 4], uint32_t c);

DBJ_MAKERESULT_DECL(Dom, dom_node *);
typedef DomResult dom_result;          /* OK: r.ok.my_value. ERR: r.err.{code,location,message} */

/* See dom_parse.c's own top-of-file comment for what is accepted and the
   "after the parse, in this order" note on images and styles. */
[[nodiscard]] dom_result dom_parse(size_t len, const char src[static len]);