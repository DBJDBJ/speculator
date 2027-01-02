/*
 dom_parse.c -- simple HTML straight into dom_node. C23.
 Built as an ordinary translation unit of this project; include html's dom_node.h
 header to call it, same as any other src/html .c file.

   dom_result r = dom_parse(len, text);   // DBJ_RESULT_IS_OK(r): r.ok.my_value
                                           // DBJ_RESULT_IS_ERR(r): r.err.message
   ...
   dom_free(r.ok.my_value);               // before you release text

 LIFETIME
   Slices point into the source text unless 'owned' is set. The source text must
   live as long as the DOM.

 MEMORY
   Each node, attribute and owned string is its own heap block, so a DOM that
   changes can release a single node. An arena could not do that.

 WHAT IS ACCEPTED
   One root element, UTF-8 only. A malformed-but-recognisable structure (an
   unclosed tag, a duplicate attribute, a mis-nested closing tag, ...) is
   repaired the way a real browser's forgiving parser would, approximately --
   see architecture/feasible/application/media_errors/malformed_html.md. Only
   a document with no element at all, or a real allocation failure, still
   fails outright (HTML_ERR_NO_ROOT / HTML_ERR_OUT_OF_MEMORY).

 AFTER THE PARSE
   1. styles: 'style' is zeroed here. dom_next() visits a parent before its
      children, so one pass is enough for inheritance.
*/
#include "html/dom_node.h"
#include "html/layout.h"        /* free_text() */
#include <dbj_defer.h>
#include "css/grid.h"            /* css_grid_tracks_free() */
#include "css/values.h"          /* css_custom_properties_free() */
#include <dbj_alloc.h>           /* DBJ_FREE: matched rules are allocated with DBJ_MALLOC, by src/css/selectors.c */
#include <dbj_log.h> /* DBJ_WARN_LOG: every recovery below logs, visibly, never a silent patch */
#include <dbj_str_view.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The parser reports one reason per failure (see fail() below); that reason's message,
   plus the line it happened on, is folded into err.message, so DOM_ERR_PARSE is the
   only code this result type ever carries. */
enum : unsigned short { DOM_ERR_PARSE = DBJ_ERR_USER };

/* One tag per distinct condition dom_parse() can meet -- the full list, and which of
   these actually abort the parse (HTML_ERR_NO_ROOT, HTML_ERR_OUT_OF_MEMORY only) versus
   which recover in place, is the table in malformed_html.md's "Per-error handling". */
typedef enum : unsigned char
{
    HTML_ERR_NONE = 0,
    HTML_ERR_NAME_EXPECTED,
    HTML_ERR_TAG_UNCLOSED,
    HTML_ERR_ATTR_NAME_EXPECTED,
    HTML_ERR_DUPLICATE_ATTRIBUTE,
    HTML_ERR_ATTR_VALUE_UNCLOSED,
    HTML_ERR_ATTR_VALUE_EXPECTED,
    HTML_ERR_RAWTEXT_UNCLOSED,
    HTML_ERR_COMMENT_UNCLOSED,
    HTML_ERR_PI_UNCLOSED,
    HTML_ERR_BANG_UNCLOSED,
    HTML_ERR_UNKNOWN_BANG,
    HTML_ERR_CLOSE_WITHOUT_OPEN,
    HTML_ERR_CLOSE_MISMATCH,
    HTML_ERR_GT_EXPECTED,
    HTML_ERR_SECOND_ROOT,
    HTML_ERR_TEXT_OUTSIDE_ROOT,
    HTML_ERR_ELEMENT_UNCLOSED,
    HTML_ERR_NO_ROOT,
    HTML_ERR_OUT_OF_MEMORY,
} html_parse_error;

/* No default case: -Wswitch-enum catches a tag added here without a message added
   below, the same discipline this repo's core principles ask for everywhere else. */
[[nodiscard]] static const char *error_message(html_parse_error error)
{
    /* Assigned in the switch below, returned once after it -- same shape as
       open_page_font()'s switch in src/html/inline_layout.c, so -Wreturn-type does not
       need a default case added to this exhaustive switch to see every path return. */
    const char *message = "";
    switch (error)
    {
    case HTML_ERR_NONE:                message = ""; break;
    case HTML_ERR_NAME_EXPECTED:       message = "name expected"; break;
    case HTML_ERR_TAG_UNCLOSED:        message = "tag not closed"; break;
    case HTML_ERR_ATTR_NAME_EXPECTED:  message = "attribute name expected"; break;
    case HTML_ERR_DUPLICATE_ATTRIBUTE: message = "duplicate attribute"; break;
    case HTML_ERR_ATTR_VALUE_UNCLOSED: message = "attribute value not closed"; break;
    case HTML_ERR_ATTR_VALUE_EXPECTED: message = "attribute value expected"; break;
    case HTML_ERR_RAWTEXT_UNCLOSED:    message = "script, style, title or textarea not closed"; break;
    case HTML_ERR_COMMENT_UNCLOSED:    message = "comment not closed"; break;
    case HTML_ERR_PI_UNCLOSED:         message = "'<?' not closed"; break;
    case HTML_ERR_BANG_UNCLOSED:       message = "'<!' not closed"; break;
    case HTML_ERR_UNKNOWN_BANG:        message = "only <!DOCTYPE> expected"; break;
    case HTML_ERR_CLOSE_WITHOUT_OPEN:  message = "closing tag without opening tag"; break;
    case HTML_ERR_CLOSE_MISMATCH:      message = "closing tag does not match"; break;
    case HTML_ERR_GT_EXPECTED:         message = "'>' expected"; break;
    case HTML_ERR_SECOND_ROOT:         message = "second root element"; break;
    case HTML_ERR_TEXT_OUTSIDE_ROOT:   message = "text outside the root element"; break;
    case HTML_ERR_ELEMENT_UNCLOSED:    message = "element not closed"; break;
    case HTML_ERR_NO_ROOT:             message = "no root element"; break;
    case HTML_ERR_OUT_OF_MEMORY:       message = "out of memory"; break;
    }
    return message;
}

/* ---------- scanner ---------- */

/* Internal to the parser. Not zero terminated: never print it with a plain %s. */
typedef struct { const char *ptr; size_t len; } view;

static view          to_view(dbj_str_slice s) { return (view){ slice_ptr(s), slice_len(s) }; }
static dbj_str_slice to_slice(view v)         { return slice_make(v.len, v.ptr); }

typedef struct { const char *beg, *cur, *end; html_parse_error error; } parser;

[[nodiscard]] static size_t line_at(const parser *p)
{
    size_t line = 1;
    for (const char *at = p->beg; at < p->cur; ++at) line += *at == '\n';
    return line;
}

/* The first real failure wins: a parse that reaches HTML_ERR_NO_ROOT or
   HTML_ERR_OUT_OF_MEMORY stays failed even if one happened first. */
static bool fail(parser *p, html_parse_error error)
{
    if (!p->error) p->error = error;
    return false;
}

/* Every recovery calls this instead of fail(): p->error stays HTML_ERR_NONE (the parse
   is not failing), but the decision is still visible, in speculator.log, named by the
   same tag malformed_html.md's table uses -- never a silent patch. */
static void recover(const parser *p, html_parse_error error)
{
    DBJ_WARN_LOG("recovered from malformed HTML, line %zu: %s", line_at(p), error_message(error));
}

static bool view_eq(view a, view b)
{
    return a.len == b.len && memcmp(a.ptr, b.ptr, a.len) == 0;
}

static bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

static bool is_name_start(char c)
{
    unsigned char u = (unsigned char)c;    /* any non-ASCII UTF-8 byte is accepted */
    return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || u == '_' || u == ':' || u >= 0x80;
}

static bool is_name_char(char c)
{
    return is_name_start(c) || (c >= '0' && c <= '9') || c == '-' || c == '.';
}

static bool skip_space(parser *p)
{
    const char *from = p->cur;
    while (p->cur < p->end && is_space(*p->cur)) ++p->cur;
    return p->cur > from;
}

/* consume the literal if it is next */
static bool accept(parser *p, const char *lit)
{
    size_t n = strlen(lit);
    if ((size_t)(p->end - p->cur) < n || memcmp(p->cur, lit, n) != 0) return false;
    p->cur += n;
    return true;
}

/* everything up to the literal; the literal is consumed too */
static bool take_until(parser *p, const char *lit, view *out)
{
    for (const char *from = p->cur; p->cur < p->end; ++p->cur) {
        const char *at = p->cur;
        if (accept(p, lit)) { *out = (view){ from, (size_t)(at - from) }; return true; }
    }
    return false;
}

/* Skips ahead to and past the next '>', or to EOF if none remains -- the shared
   "keep whatever was parsed so far" recovery for a tag whose '>' never arrives, or
   for a bogus tag to be ignored outright. Never touches 'v': callers that still need
   the tag name just parsed (take_name()'s own *out) use this instead of reusing it. */
static void skip_to_tag_end(parser *p)
{
    view discarded;
    if (!take_until(p, ">", &discarded)) p->cur = p->end;
}

/* Does not call fail(): on failure the two call sites below decide for themselves
   whether to recover or, in the one case that is unreachable in practice, abort. */
static bool take_name(parser *p, view *out)
{
    const char *from = p->cur;
    if (p->cur == p->end || !is_name_start(*p->cur)) return false;
    while (p->cur < p->end && is_name_char(*p->cur)) ++p->cur;
    *out = (view){ from, (size_t)(p->cur - from) };
    return true;
}

/* ---------- names: ASCII case-insensitive ---------- */

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static bool same_name(view a, view b)
{
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i)
        if (lower(a.ptr[i]) != lower(b.ptr[i])) return false;
    return true;
}

static bool html_is(view name, const char *what) { return same_name(name, (view){ what, strlen(what) }); }

static bool is_void(view name)
{
    static const dbj_str_view names[] = {
        DBJ_SS_INIT("area"),  DBJ_SS_INIT("base"), DBJ_SS_INIT("br"),    DBJ_SS_INIT("col"),
        DBJ_SS_INIT("embed"), DBJ_SS_INIT("hr"),   DBJ_SS_INIT("img"),   DBJ_SS_INIT("input"),
        DBJ_SS_INIT("link"),  DBJ_SS_INIT("meta"), DBJ_SS_INIT("source"),DBJ_SS_INIT("track"),
        DBJ_SS_INIT("wbr")};
    for (size_t i = 0; i < sizeof names / sizeof *names; ++i)
        if (html_is(name, names[i].data)) return true;
    return false;
}

/* HTML5's implied end tags (the subset this parser applies): opening newTag while
   openTag is still open closes openTag first, instead of nesting it as a child --
   valid HTML, no </tag> required, so the one this implicitly closes is not an error
   worth recover()'ing. li, p and option close their own kind; dt and dd close each
   other, a definition list alternating them; so do td and th, a row switching cell
   kinds; tr also closes a td or th still open directly inside it -- the caller loops,
   so the same step then closes the tr before that, once openTag is that tr itself. */
static bool implies_close(view newTag, view openTag)
{
    if (html_is(newTag, "li"))     return html_is(openTag, "li");
    if (html_is(newTag, "p"))      return html_is(openTag, "p");
    if (html_is(newTag, "option")) return html_is(openTag, "option");
    if (html_is(newTag, "dt") || html_is(newTag, "dd"))
        return html_is(openTag, "dt") || html_is(openTag, "dd");
    if (html_is(newTag, "td") || html_is(newTag, "th"))
        return html_is(openTag, "td") || html_is(openTag, "th");
    if (html_is(newTag, "tr"))
        return html_is(openTag, "td") || html_is(openTag, "th") || html_is(openTag, "tr");
    return false;
}

/* ---------- entities ---------- */

size_t dom_put_utf8(char o[static 4], uint32_t c)
{
    if (c < 0x80)    { o[0] = (char)c; return 1; }
    if (c < 0x800)   { o[0] = (char)(0xC0 | c >> 6);
                       o[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { o[0] = (char)(0xE0 | c >> 12);
                       o[1] = (char)(0x80 | (c >> 6 & 63));
                       o[2] = (char)(0x80 | (c & 63)); return 3; }
    o[0] = (char)(0xF0 | c >> 18);
    o[1] = (char)(0x80 | (c >> 12 & 63));
    o[2] = (char)(0x80 | (c >> 6 & 63));
    o[3] = (char)(0x80 | (c & 63));
    return 4;
}

/* e is the part between '&' and ';'. Returns 0 if it is not valid. */
static uint32_t entity_code(view e)
{
    static const struct { view name; char c; } known[] = {
        { { "lt", 2 }, '<' },   { { "gt", 2 }, '>' },    { { "amp", 3 }, '&' },
        { { "quot", 4 }, '"' }, { { "apos", 4 }, '\'' },
    };
    for (size_t i = 0; i < sizeof known / sizeof *known; ++i)
        if (view_eq(e, known[i].name)) return (uint32_t)known[i].c;

    if (e.len < 2 || e.ptr[0] != '#') return 0;
    bool     hex  = e.ptr[1] == 'x';
    uint32_t code = 0;
    if (hex && e.len == 2) return 0;
    for (size_t i = hex ? 2 : 1; i < e.len; ++i) {
        char     c = e.ptr[i];
        uint32_t d;
        if (c >= '0' && c <= '9')             d = (uint32_t)(c - '0');
        else if (hex && c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
        else if (hex && c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
        else return 0;
        code = code * (hex ? 16 : 10) + d;
        if (code > 0x10FFFF) return 0;
    }
    if (code < 0x20 && code != 9 && code != 10 && code != 13) return 0;
    if ((code >= 0xD800 && code <= 0xDFFF) || code == 0xFFFE || code == 0xFFFF) return 0;
    return code;
}

/* The common names only, HTML has over 2000. Add what your pages use: a name
   that is missing here stays in the text as written. */
static uint32_t html_entity(view e)
{
    static const struct { const char *name; uint32_t code; } known[] = {
        { "nbsp", 0xA0 },     { "copy", 0xA9 },     { "reg", 0xAE },      { "deg", 0xB0 },
        { "middot", 0xB7 },   { "laquo", 0xAB },    { "raquo", 0xBB },    { "times", 0xD7 },
        { "pound", 0xA3 },    { "sect", 0xA7 },     { "euro", 0x20AC },   { "trade", 0x2122 },
        { "ndash", 0x2013 },  { "mdash", 0x2014 },  { "lsquo", 0x2018 },  { "rsquo", 0x2019 },
        { "ldquo", 0x201C },  { "rdquo", 0x201D },  { "bull", 0x2022 },   { "hellip", 0x2026 },
        { "larr", 0x2190 },   { "uarr", 0x2191 },   { "rarr", 0x2192 },   { "darr", 0x2193 },
        { "minus", 0x2212 },  { "ne", 0x2260 },     { "le", 0x2264 },     { "ge", 0x2265 },
    };
    for (size_t i = 0; i < sizeof known / sizeof *known; ++i)   /* case matters here */
        if (view_eq(e, (view){ known[i].name, strlen(known[i].name) })) return known[i].code;
    return entity_code(e);
}

/* ---------- nodes ---------- */

/* Adds child as the last child of parent. child must not be in a tree already:
   unhook it from there first. */
void dom_append(dom_node *parent, dom_node *child)
{
    child->parent = parent;
    child->prev   = parent->last;
    child->next   = nullptr;
    if (parent->last) parent->last->next = child; else parent->first = child;
    parent->last = child;
}

/* Unhooks n, with everything below it, from its parent. Frees nothing: n is now the
   root of its own tree, so dom_append() it elsewhere or dom_free() it.
   Does nothing if n has no parent. */
void dom_remove(dom_node *n)
{
    dom_node *up = n->parent;
    if (!up) return;
    if (n->prev) n->prev->next = n->next; else up->first = n->next;
    if (n->next) n->next->prev = n->prev; else up->last  = n->prev;
    n->parent = n->prev = n->next = nullptr;
}

/* next node in document order inside root, or nullptr; keeps *depth in step.
   For the direct children only: for (c = n->first; c; c = c->next) */
const dom_node *dom_next(const dom_node *n, const dom_node *root, int *depth)
{
    if (n->first) { ++*depth; return n->first; }
    for (; n != root; n = n->parent, --*depth)
        if (n->next) return n->next;
    return nullptr;
}

/* ->content is borrowed from the stylesheet, not ours */
static void free_matched_rules(css_content_node *list)
{
    for (css_content_node *next; list; list = next) {
        next = list->next;
        DBJ_FREE(list);
    }
}

void dom_clear_styles(dom_node *root)
{
    int depth = 0;
    for (dom_node *n = root; n; n = (dom_node *)dom_next(n, root, &depth)) {
        if (n->kind == DOM_TEXT)
            continue;
        /* ::before is the first child, ::after the last */
        for (dom_node *end; (end = n->first) && end->kind == DOM_ELEMENT && end->element.generated;) {
            dom_remove(end);
            dom_free(end);
        }
        for (dom_node *end; (end = n->last) && end->kind == DOM_ELEMENT && end->element.generated;) {
            dom_remove(end);
            dom_free(end);
        }
        free_matched_rules(n->element.styleContentNodes);
        free_matched_rules(n->element.beforeContentNodes);
        free_matched_rules(n->element.afterContentNodes);
        n->element.styleContentNodes = n->element.beforeContentNodes = n->element.afterContentNodes = nullptr;
        css_custom_properties_free(n->element.customProperties);
        n->element.customProperties = nullptr;
        if (n->element.html.enum_ == HTML_ELEMENT_SVG)
            n->element.html.svg.drawnWidth = 0; /* drawn again: it has the text colour in it */
    }
}

/* Frees a whole tree, without recursion, so deep nesting is safe. root must not be
   linked into another tree: its parent would keep a dangling pointer. */
void dom_free(dom_node *root)
{
    for (dom_node *n = root; n;) {
        if (n->first) {                    /* children first: unhook one, go down */
            dom_node *child = n->first;
            n->first = child->next;
            n = child;
            continue;
        }
        dom_node *up = n == root ? nullptr : n->parent;
        if (n->kind == DOM_TEXT) {
            free(n->text.owned);
            free_text(n->text.rendered);
        } else {
            for (dom_attr *a = n->element.attrs, *next; a; a = next) {
                next = a->next;
                free(a->owned);
                free(a);
            }
            free_matched_rules(n->element.styleContentNodes);
            free_matched_rules(n->element.beforeContentNodes);
            free_matched_rules(n->element.afterContentNodes);
            css_custom_properties_free(n->element.customProperties);
            css_grid_tracks_free(n->element.gridTracks);
            html_element_free(&n->element.html);
        }
        free(n);
        n = up;
    }
}

/* ---------- parser ---------- */

/* '<' starts markup only before a letter, '/', '!' or '?'; in "a < b" it is text */
static bool at_markup(const parser *p)
{
    if (p->end - p->cur < 2 || *p->cur != '<') return false;
    char c = lower(p->cur[1]);
    return (c >= 'a' && c <= 'z') || c == '/' || c == '!' || c == '?';
}

static dom_node *new_node(parser *p, dom_node *parent, dom_kind kind)
{
    dom_node *n = calloc(1, sizeof *n);
    if (!n) { fail(p, HTML_ERR_OUT_OF_MEMORY); return nullptr; }
    n->kind = kind;
    if (parent) dom_append(parent, n);
    return n;
}

/* No '&': a slice of the source, nothing is copied. Otherwise decoded into *owned.
   An unknown entity or a bare '&' stays as written, so "R&D" is fine. */
static bool dom_decode(parser *p, view raw, dbj_str_slice *out, char **owned)
{
    static const size_t longest = 12;      /* enough for "&#x10FFFF;" */
    *out   = to_slice(raw);
    *owned = nullptr;
    if (raw.len == 0 || !memchr(raw.ptr, '&', raw.len)) return true;

    char *buf = malloc(raw.len);           /* decoded text is never longer than raw */
    if (!buf) return fail(p, HTML_ERR_OUT_OF_MEMORY);

    size_t n = 0;
    for (const char *s = raw.ptr, *end = raw.ptr + raw.len; s < end;) {
        if (*s == '&') {
            size_t      left = (size_t)(end - s);
            const char *semi = memchr(s, ';', left < longest ? left : longest);
            uint32_t    code = semi ? html_entity((view){ s + 1, (size_t)(semi - s - 1) }) : 0;
            if (code) { n += dom_put_utf8(buf + n, code); s = semi + 1; continue; }
        }
        buf[n++] = *s++;
    }
    *out   = slice_make(n, buf);
    *owned = buf;
    return true;
}

static bool dom_text(parser *p, dom_node *open, view raw, bool decoded)
{
    if (raw.len == 0) return true;
    dom_node *n = new_node(p, open, DOM_TEXT);
    if (!n) return false;
    if (decoded) return dom_decode(p, raw, &n->text.content, &n->text.owned);
    n->text.content = to_slice(raw);
    return true;
}

/* Whitespace-only text is kept as a node: the space in <b>a</b> <i>b</i> is visible.
   So the first child of <ul> is usually text, not <li>. Check 'kind'.
   Non-blank text with nothing open (before the root starts, or after it ends) is
   folded away -- recovered, not an error, same as a real browser does. */
static bool dom_take_text(parser *p, dom_node *open)
{
    const char *from  = p->cur;
    bool        blank = true;
    for (; p->cur < p->end && !at_markup(p); ++p->cur) blank = blank && is_space(*p->cur);
    if (open) return dom_text(p, open, (view){ from, (size_t)(p->cur - from) }, true);
    if (!blank) recover(p, HTML_ERR_TEXT_OUTSIDE_ROOT);
    return true;
}

/* name | name=value | name='value' | name="value"
   <input disabled> gives an empty value: test that the attribute exists, not its value.
   A later duplicate of an already-seen name is parsed (to stay in sync with the source)
   but then discarded -- the first occurrence wins, same as a real browser. */
static bool dom_attrs(parser *p, dom_node *n)
{
    for (dom_attr **tail = &n->element.attrs;;) {
        skip_space(p);
        if (p->cur == p->end) { recover(p, HTML_ERR_TAG_UNCLOSED); return true; }
        if (*p->cur == '>' || *p->cur == '/') return true;

        const char *from = p->cur;
        while (p->cur < p->end && !is_space(*p->cur) && !strchr("=/>\"'<", *p->cur)) ++p->cur;
        view name = { from, (size_t)(p->cur - from) }, raw = { "", 0 };
        if (!name.len) { recover(p, HTML_ERR_ATTR_NAME_EXPECTED); ++p->cur; continue; }

        bool duplicate = false;
        for (dom_attr *a = n->element.attrs; a; a = a->next)
            if (same_name(to_view(a->name), name)) { duplicate = true; break; }
        if (duplicate) recover(p, HTML_ERR_DUPLICATE_ATTRIBUTE);

        skip_space(p);
        if (accept(p, "=")) {
            skip_space(p);
            const char *quote = accept(p, "\"") ? "\"" : accept(p, "'") ? "'" : nullptr;
            if (quote) {
                if (!take_until(p, quote, &raw)) {
                    recover(p, HTML_ERR_ATTR_VALUE_UNCLOSED);
                    raw = (view){ p->cur, (size_t)(p->end - p->cur) };
                    p->cur = p->end;
                }
            } else {
                from = p->cur;
                while (p->cur < p->end && !is_space(*p->cur) && *p->cur != '>') ++p->cur;
                raw = (view){ from, (size_t)(p->cur - from) };
                if (!raw.len) recover(p, HTML_ERR_ATTR_VALUE_EXPECTED); /* raw stays "": attr="" */
            }
        }

        if (duplicate) continue;

        dom_attr *a = calloc(1, sizeof *a);
        if (!a) return fail(p, HTML_ERR_OUT_OF_MEMORY);
        *tail = a;                         /* linked first, so dom_free() always finds it */
        tail  = &a->next;
        a->name = to_slice(name);
        if (!dom_decode(p, raw, &a->value, &a->owned)) return false;
    }
}

/* script, style, title, textarea: only text up to their own closing tag. EOF before
   that closing tag arrives implicitly closes it there, same as a real browser. */
static bool dom_raw(parser *p, dom_node *n, bool decoded)
{
    view name = to_view(n->element.name);
    const char *from = p->cur;
    for (; p->cur < p->end; ++p->cur) {
        const char *at = p->cur;
        if (!accept(p, "</")) continue;
        if ((size_t)(p->end - p->cur) >= name.len && same_name((view){ p->cur, name.len }, name)) {
            p->cur += name.len;
            skip_space(p);
            if (accept(p, ">")) return dom_text(p, n, (view){ from, (size_t)(at - from) }, decoded);
        }
        p->cur = at;
    }
    recover(p, HTML_ERR_RAWTEXT_UNCLOSED);
    return dom_text(p, n, (view){ from, (size_t)(p->cur - from) }, decoded);
}

dom_result dom_parse(size_t len, const char src[static len])
{
    parser    p    = { src, src, src + len, HTML_ERR_NONE };
    dom_node *root = nullptr, *open = nullptr;   /* open: innermost unclosed element */
    view      v;

    accept(&p, "\xEF\xBB\xBF");            /* UTF-8 BOM */

    while (!p.error && p.cur < p.end) {
        if (!at_markup(&p)) { dom_take_text(&p, open); continue; }
        const char *markupStart = p.cur; /* '<', before any branch below consumes it */

        if (accept(&p, "<!--")) {
            if (!take_until(&p, "-->", &v)) { recover(&p, HTML_ERR_COMMENT_UNCLOSED); p.cur = p.end; }
        }
        else if (accept(&p, "<?")) {
            if (!take_until(&p, ">", &v)) { recover(&p, HTML_ERR_PI_UNCLOSED); p.cur = p.end; }
        }
        else if (accept(&p, "<!")) {
            if (!take_until(&p, ">", &v)) { recover(&p, HTML_ERR_BANG_UNCLOSED); p.cur = p.end; }
            else if (v.len < 7 || !html_is((view){ v.ptr, 7 }, "doctype")) recover(&p, HTML_ERR_UNKNOWN_BANG);
        }
        else if (accept(&p, "</")) {
            if (!open) { recover(&p, HTML_ERR_CLOSE_WITHOUT_OPEN); skip_to_tag_end(&p); continue; }
            if (!take_name(&p, &v)) { recover(&p, HTML_ERR_NAME_EXPECTED); skip_to_tag_end(&p); continue; }

            if (html_is(v, "br")) {
                /* A stray </br> is not malformed: a real browser turns it into an
                   empty <br>, the same void element <br> itself makes, instead of
                   trying to close anything. No recover() -- an accepted alternate
                   spelling, not an error. */
                skip_space(&p);
                if (!accept(&p, ">")) { recover(&p, HTML_ERR_GT_EXPECTED); skip_to_tag_end(&p); }
                dom_node *n = new_node(&p, open, DOM_ELEMENT);
                if (!n) break;
                n->element.name = to_slice(v);
                n->element.html = html_element_make(n->element.name);
                n->element.outer = slice_make((size_t)(p.cur - markupStart), markupStart);
                continue;
            }

            if (!same_name(v, to_view(open->element.name))) {
                recover(&p, HTML_ERR_CLOSE_MISMATCH);
                /* 'open's own parent chain is already the stack of currently-open
                   elements, innermost first -- no separate stack to maintain. */
                dom_node *target = open->parent;
                while (target && !same_name(to_view(target->element.name), v)) target = target->parent;
                if (!target) { skip_to_tag_end(&p); continue; } /* matches nothing open: ignore it */

                /* implicitly close every element from 'open' up to, but not
                   including, 'target' -- the shared code below closes 'target' itself */
                for (dom_node *node = open; node != target; node = node->parent)
                    node->element.outer = slice_make((size_t)(p.cur - slice_ptr(node->element.outer)), slice_ptr(node->element.outer));
                open = target;
            }
            skip_space(&p);
            if (!accept(&p, ">")) { recover(&p, HTML_ERR_GT_EXPECTED); skip_to_tag_end(&p); }
            /* open->element.outer.ptr still holds the opening '<' stashed below;
               now that the matching close has been consumed, its length is known too. */
            open->element.outer = slice_make((size_t)(p.cur - slice_ptr(open->element.outer)), slice_ptr(open->element.outer));
            open = open->parent;
        }
        else {
            const char *tagStart = p.cur;  /* '<' */
            ++p.cur;
            if (!open && root) { recover(&p, HTML_ERR_SECOND_ROOT); p.cur = p.end; continue; }
            if (!take_name(&p, &v)) { fail(&p, HTML_ERR_NAME_EXPECTED); break; } /* unreachable: at_markup() already checked */

            while (open && implies_close(v, to_view(open->element.name))) {
                open->element.outer = slice_make((size_t)(tagStart - slice_ptr(open->element.outer)), slice_ptr(open->element.outer));
                open = open->parent;
            }

            dom_node *n = new_node(&p, open, DOM_ELEMENT);
            if (!n) break;
            if (!root) root = n;
            n->element.name = to_slice(v);
            /* attributes are not parsed yet: html_element_make() sees only the tag name */
            n->element.html = html_element_make(n->element.name);
            if (!dom_attrs(&p, n)) break;
            /* <br/>, and <path/> in inline SVG. A browser treats <div/> as open, here it is closed. */
            if (accept(&p, "/>")) { n->element.outer = slice_make((size_t)(p.cur - tagStart), tagStart); continue; }
            if (!accept(&p, ">")) { recover(&p, HTML_ERR_GT_EXPECTED); skip_to_tag_end(&p); }
            if (is_void(v)) { n->element.outer = slice_make((size_t)(p.cur - tagStart), tagStart); continue; }

            /* HTML ignores one newline right after these two tags */
            if (html_is(v, "pre") || html_is(v, "textarea")) (void)(accept(&p, "\r\n") || accept(&p, "\n"));

            if (html_is(v, "script") || html_is(v, "style")) {
                dom_raw(&p, n, false);
                n->element.outer = slice_make((size_t)(p.cur - tagStart), tagStart);
            } else if (html_is(v, "title") || html_is(v, "textarea")) {
                dom_raw(&p, n, true);
                n->element.outer = slice_make((size_t)(p.cur - tagStart), tagStart);
            } else {
                /* Length unknown until the matching close tag; stash the start now,
                   the '</' branch above fixes the length up once it is known. */
                n->element.outer = slice_make(0, tagStart);
                open = n;
            }
        }
    }
    if (open) {
        recover(&p, HTML_ERR_ELEMENT_UNCLOSED);
        for (dom_node *node = open; node; node = node->parent)
            node->element.outer = slice_make((size_t)(p.cur - slice_ptr(node->element.outer)), slice_ptr(node->element.outer));
    }
    if (!root) fail(&p, HTML_ERR_NO_ROOT);
    if (!p.error) return DBJ_RESULT_OK(Dom, root);

    dom_free(root);
    char msg[96];
    snprintf(msg, sizeof msg, "line %zu: %s", line_at(&p), error_message(p.error));
    const char *msg_text = msg;    /* decayed to a pointer: msg_ ? msg_ : "" in the macro below then tests a value, not an array address */

    dom_result result;
    DBJ_RESULT_ERR_RT(Dom, result, DOM_ERR_PARSE, __func__, msg_text);
    return result;
}
