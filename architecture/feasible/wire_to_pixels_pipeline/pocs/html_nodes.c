/*
 html_nodes.c -- simple, well formed HTML to a node tree. C23.
 Strings are lib/dbj_str_slice.h, results lib/dbj_result.h, cleanup lib/dbj_defer.h.
 Memory is one tlsf/ heap given by the caller. No recursion.

   make && ./html_nodes < page.html

 Names and text are slices of the source text, so the source must outlive the tree.
 Only text containing '&' is copied: decoded into a heap block its node owns.

 Every non-void element must be closed. Omitted or crossed tags are errors, not repaired.
*/
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <dbj_defer.h>
#include <dbj_result.h>
#include <dbj_str_slice.h>
#include <tlsf.h>

/* ---------- nodes ---------- */

typedef struct html_attr html_attr;
struct html_attr {
    dbj_str_slice name, value;
    char         *owned;                   /* decoded value, or nullptr: value is source text */
    html_attr    *next;
};

typedef enum : unsigned char { HTML_ELEMENT, HTML_TEXT } html_kind;

typedef struct html_node html_node;
struct html_node {
    html_kind  kind;
    dbj_str_slice name;                    /* HTML_ELEMENT */
    dbj_str_slice text;                    /* HTML_TEXT    */
    char      *owned;                      /* decoded text, or nullptr: text is source text */
    html_attr *attrs;
    html_node *parent, *first, *last, *next;
};

/* HtmlResult: ok.my_value is the root, to be released with html_free() */
DBJ_MAKERESULT_DECL(Html, html_node *);

enum : unsigned short {
    HTML_ERR_SYNTAX = DBJ_ERR_USER,        /* ERR:   message is "line N: what is wrong" */
    HTML_ERR_MEMORY,                       /* FATAL: the heap is full */
};

/* ---------- scanner ---------- */

typedef struct {
    char       *beg, *cur, *end;
    tlsf_t      heap;
    const char *error;
    bool        heap_full;
} parser;

static bool fail(parser *p, const char *why)
{
    if (!p->error) p->error = why;
    return false;
}

/* zeroed heap block, or nullptr when the heap is full */
static void *heap_alloc(parser *p, size_t size)
{
    void *block = tlsf_malloc(p->heap, size);
    if (!block) { p->heap_full = true; fail(p, "heap full"); return nullptr; }
    return memset(block, 0, size);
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
    char *from = p->cur;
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
static bool take_until(parser *p, const char *lit, dbj_str_slice *out)
{
    for (char *from = p->cur; p->cur < p->end; ++p->cur) {
        char *at = p->cur;
        if (accept(p, lit)) { *out = (dbj_str_slice){ from, at - from }; return true; }
    }
    return false;
}

static bool take_name(parser *p, dbj_str_slice *out)
{
    char *from = p->cur;
    if (p->cur == p->end || !is_name_start(*p->cur)) return fail(p, "name expected");
    while (p->cur < p->end && is_name_char(*p->cur)) ++p->cur;
    *out = (dbj_str_slice){ from, p->cur - from };
    return true;
}

/* ---------- entities ---------- */

static size_t put_utf8(char *o, uint32_t c)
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
static uint32_t entity_code(dbj_str_slice e)
{
    static const struct { dbj_str_slice name; char c; } known[] = {
        { { "lt", 2 }, '<' },   { { "gt", 2 }, '>' },    { { "amp", 3 }, '&' },
        { { "quot", 4 }, '"' }, { { "apos", 4 }, '\'' },
    };
    for (size_t i = 0; i < sizeof known / sizeof *known; ++i)
        if (dbj_str_slice_equals(e, known[i].name)) return (uint32_t)known[i].c;

    if (e.len < 2 || e.data[0] != '#') return 0;
    bool     hex  = e.data[1] == 'x';
    uint32_t code = 0;
    if (hex && e.len == 2) return 0;
    for (ptrdiff_t i = hex ? 2 : 1; i < e.len; ++i) {
        char     c = e.data[i];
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

static html_node *add_node(parser *p, html_node *parent, html_kind kind)
{
    html_node *n = heap_alloc(p, sizeof *n);
    if (!n) return nullptr;
    n->kind   = kind;
    n->parent = parent;
    if (parent) {
        if (parent->last) parent->last->next = n; else parent->first = n;
        parent->last = n;
    }
    return n;
}

/* releases root and everything below it; nullptr is fine. Children go first,
   so each parent is met again, childless, once its last child is gone. */
void html_free(tlsf_t heap, html_node *root)
{
    for (html_node *node = root; node;) {
        if (node->first) {
            html_node *child = node->first;
            node->first = nullptr;
            node = child;
            continue;
        }
        html_node *after = node == root ? nullptr : node->next ? node->next : node->parent;
        for (html_attr *attr = node->attrs; attr;) {
            html_attr *next = attr->next;
            tlsf_free(heap, attr->owned);
            tlsf_free(heap, attr);
            attr = next;
        }
        tlsf_free(heap, node->owned);
        tlsf_free(heap, node);
        node = after;
    }
}

/* ---------- traversal ---------- */

/* next node in document order inside root, or nullptr; keeps *depth in step */
const html_node *html_next(const html_node *n, const html_node *root, int *depth)
{
    if (n->first) { ++*depth; return n->first; }
    for (; n != root; n = n->parent, --*depth)
        if (n->next) return n->next;
    return nullptr;
}

/* ---------- names: ASCII case-insensitive ---------- */

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static bool same_name(dbj_str_slice a, dbj_str_slice b)
{
    if (a.len != b.len) return false;
    for (ptrdiff_t i = 0; i < a.len; ++i)
        if (lower(a.data[i]) != lower(b.data[i])) return false;
    return true;
}

bool html_is(dbj_str_slice name, const char *what) { return same_name(name, (dbj_str_slice){ (char *)what, (ptrdiff_t)strlen(what) }); }

static bool is_void(dbj_str_slice name)
{
    static const char *const names[] = { "area", "base", "br", "col", "embed", "hr", "img",
                                         "input", "link", "meta", "source", "track", "wbr" };
    for (size_t i = 0; i < sizeof names / sizeof *names; ++i)
        if (html_is(name, names[i])) return true;
    return false;
}

/* ---------- entities ---------- */

static uint32_t html_entity(dbj_str_slice e)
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
        if (dbj_str_slice_equals(e, (dbj_str_slice){ (char *)known[i].name, (ptrdiff_t)strlen(known[i].name) })) return known[i].code;
    return entity_code(e);
}

/* no '&': returned as is. Otherwise decoded into a heap block, never longer
   than raw, that *owned then points to. An unknown entity or a bare '&' stays as written. */
static bool html_decode(parser *p, dbj_str_slice raw, dbj_str_slice *out, char **owned)
{
    static const ptrdiff_t longest = 12;         /* enough for "&#x10FFFF;" */
    *out = raw;
    if (raw.len == 0 || !memchr(raw.data, '&', (size_t)raw.len)) return true;

    char *buf = heap_alloc(p, (size_t)raw.len);
    if (!buf) return false;
    *owned = buf;

    ptrdiff_t n = 0;
    for (char *s = raw.data, *end = raw.data + raw.len; s < end;) {
        if (*s == '&') {
            ptrdiff_t left = end - s;
            char     *semi = memchr(s, ';', (size_t)(left < longest ? left : longest));
            uint32_t  code = semi ? html_entity((dbj_str_slice){ s + 1, semi - s - 1 }) : 0;
            if (code) { n += (ptrdiff_t)put_utf8(buf + n, code); s = semi + 1; continue; }
        }
        buf[n++] = *s++;
    }
    *out = (dbj_str_slice){ buf, n };
    return true;
}

/* ---------- parser ---------- */

/* '<' starts markup only before a letter, '/', '!' or '?'; in "a < b" it is text */
static bool at_markup(const parser *p)
{
    if (p->end - p->cur < 2 || *p->cur != '<') return false;
    char c = lower(p->cur[1]);
    return (c >= 'a' && c <= 'z') || c == '/' || c == '!' || c == '?';
}

static bool add_text(parser *p, html_node *open, dbj_str_slice raw, bool decoded)
{
    if (raw.len == 0) return true;
    html_node *n = add_node(p, open, HTML_TEXT);
    if (!n) return false;
    if (decoded) return html_decode(p, raw, &n->text, &n->owned);
    n->text = raw;
    return true;
}

static bool html_text(parser *p, html_node *open)
{
    char *from  = p->cur;
    bool        blank = true;
    for (; p->cur < p->end && !at_markup(p); ++p->cur) blank = blank && is_space(*p->cur);
    if (open)  return add_text(p, open, (dbj_str_slice){ from, p->cur - from }, true);
    if (blank) return true;
    p->cur = from;
    return fail(p, "text outside the root element");
}

/* name | name=value | name='value' | name="value" */
static bool html_attrs(parser *p, html_node *n)
{
    for (html_attr **tail = &n->attrs;;) {
        skip_space(p);
        if (p->cur == p->end) return fail(p, "tag not closed");
        if (*p->cur == '>' || *p->cur == '/') return true;

        char *from = p->cur;
        while (p->cur < p->end && !is_space(*p->cur) && !strchr("=/>\"'<", *p->cur)) ++p->cur;
        dbj_str_slice name = { from, p->cur - from }, raw = { "", 0 };
        if (!name.len) return fail(p, "attribute name expected");
        for (html_attr *a = n->attrs; a; a = a->next)
            if (same_name(a->name, name)) return fail(p, "duplicate attribute");

        skip_space(p);
        if (accept(p, "=")) {
            skip_space(p);
            const char *quote = accept(p, "\"") ? "\"" : accept(p, "'") ? "'" : nullptr;
            if (quote) {
                if (!take_until(p, quote, &raw)) return fail(p, "attribute value not closed");
            } else {
                from = p->cur;
                while (p->cur < p->end && !is_space(*p->cur) && *p->cur != '>') ++p->cur;
                raw = (dbj_str_slice){ from, p->cur - from };
                if (!raw.len) return fail(p, "attribute value expected");
            }
        }

        html_attr *a = heap_alloc(p, sizeof *a);
        if (!a) return false;
        a->name = name;
        *tail = a;                         /* linked before decoding, so html_free() sees it */
        tail  = &a->next;
        if (!html_decode(p, raw, &a->value, &a->owned)) return false;
    }
}

/* script, style, title, textarea: no tags inside, only text up to their own closing tag */
static bool html_raw(parser *p, html_node *n, bool decoded)
{
    for (char *from = p->cur; p->cur < p->end; ++p->cur) {
        char *at = p->cur;
        if (!accept(p, "</")) continue;
        if (p->end - p->cur >= n->name.len
            && same_name((dbj_str_slice){ p->cur, n->name.len }, n->name)) {
            p->cur += n->name.len;
            skip_space(p);
            if (accept(p, ">")) return add_text(p, n, (dbj_str_slice){ from, at - from }, decoded);
        }
        p->cur = at;
    }
    return fail(p, "script, style, title or textarea not closed");
}

/* on ERR and FATAL nothing stays allocated */
HtmlResult html_parse(dbj_str_slice src, tlsf_t heap)
{
    parser    p    = { .beg = src.data, .cur = src.data, .end = src.data + src.len, .heap = heap };
    html_node *root = nullptr, *open = nullptr;   /* open: innermost unclosed element */
    dbj_str_slice      v;

    accept(&p, "\xEF\xBB\xBF");            /* UTF-8 BOM */

    while (!p.error && p.cur < p.end) {
        if (!at_markup(&p)) { html_text(&p, open); continue; }

        if (accept(&p, "<!--")) {
            if (!take_until(&p, "-->", &v)) fail(&p, "comment not closed");
        }
        else if (accept(&p, "<?")) {
            if (!take_until(&p, ">", &v)) fail(&p, "'<?' not closed");
        }
        else if (accept(&p, "<!")) {
            if (!take_until(&p, ">", &v)) fail(&p, "'<!' not closed");
            else if (v.len < 7 || !html_is((dbj_str_slice){ v.data, 7 }, "doctype")) fail(&p, "only <!DOCTYPE> expected");
        }
        else if (accept(&p, "</")) {
            if (!open) { fail(&p, "closing tag without opening tag"); break; }
            if (!take_name(&p, &v)) break;
            if (!same_name(v, open->name)) { fail(&p, "closing tag does not match"); break; }
            skip_space(&p);
            if (!accept(&p, ">")) { fail(&p, "'>' expected"); break; }
            open = open->parent;
        }
        else {
            ++p.cur;                       /* '<' */
            if (!open && root) { fail(&p, "second root element"); break; }
            if (!take_name(&p, &v)) break;
            html_node *n = add_node(&p, open, HTML_ELEMENT);
            if (!n) break;
            n->name = v;
            if (!root) root = n;
            if (!html_attrs(&p, n)) break;
            if (accept(&p, "/>")) continue;      /* <br/>, and <path/> in inline SVG */
            if (!accept(&p, ">")) { fail(&p, "'>' expected"); break; }
            if (is_void(v)) continue;

            /* HTML ignores one newline right after these two tags */
            if (html_is(v, "pre") || html_is(v, "textarea")) (void)(accept(&p, "\r\n") || accept(&p, "\n"));

            if (html_is(v, "script") || html_is(v, "style"))        html_raw(&p, n, false);
            else if (html_is(v, "title") || html_is(v, "textarea")) html_raw(&p, n, true);
            else open = n;
        }
    }
    if (open)  fail(&p, "element not closed");
    if (!root) fail(&p, "no root element");

    if (!p.error) return DBJ_RESULT_OK(Html, root);

    html_free(heap, root);
    if (p.heap_full) return DBJ_RESULT_FATAL(Html, HTML_ERR_MEMORY, __func__, "heap full");

    size_t line = 1;
    for (const char *at = p.beg; at < p.cur; ++at) line += *at == '\n';
    char buffer[128];
    const char *message = buffer;
    snprintf(buffer, sizeof buffer, "line %zu: %s", line, p.error);
    HtmlResult result;
    DBJ_RESULT_ERR_RT(Html, result, HTML_ERR_SYNTAX, __func__, message);
    return result;
}

/* ---------- demo: print the tree of stdin, whitespace-only text left out ---------- */
// HTML_NO_MAIN switches off the demo main(), so you can use the parser 
// from your own program. Define it before the include:
#ifndef HTML_NO_MAIN

static bool is_blank(dbj_str_slice v)
{
    for (ptrdiff_t i = 0; i < v.len; ++i)
        if (!is_space(v.data[i])) return false;
    return true;
}


static void print_tree(const html_node *root)
{
    int depth = 0;
    for (const html_node *n = root; n; n = html_next(n, root, &depth)) {
        if (n->kind == HTML_TEXT && is_blank(n->text)) continue;
        printf("%*s", depth * 2, "");
        if (n->kind == HTML_TEXT) { printf("\"%.*s\"\n", VIEW(n->text)); continue; }
        printf("%.*s", VIEW(n->name));
        for (const html_attr *a = n->attrs; a; a = a->next)
            printf(" [%.*s = %.*s]", VIEW(a->name), VIEW(a->value));
        putchar('\n');
    }
}

static void add_used([[maybe_unused]] void *block, size_t size, int used, void *total)
{
    if (used) *(size_t *)total += size;
}

static size_t heap_used(tlsf_t heap)
{
    size_t total = 0;
    tlsf_walk_pool(tlsf_get_pool(heap), add_used, &total);
    return total;
}

// pipe into this from CLI
int main(void)
{
    static char text[1 << 20];
    alignas(max_align_t) static unsigned char memory[16 << 20];

    size_t len = fread(text, 1, sizeof text, stdin);
    if (len == sizeof text) { fputs("input too big\n", stderr); return 1; }

    tlsf_t heap = tlsf_create_with_pool(memory, sizeof memory);
    if (!heap) { fputs("no heap\n", stderr); return 1; }
    defer { tlsf_destroy(heap); }

    HtmlResult parsed = html_parse((dbj_str_slice){ text, (ptrdiff_t)len }, heap);
    if (!DBJ_RESULT_IS_OK(parsed)) { fprintf(stderr, "%s\n", parsed.err.message); return 1; }

    html_node *root = parsed.ok.my_value;
    defer {
        html_free(heap, root);
        fprintf(stderr, "heap after html_free: %zu bytes\n", heap_used(heap));
    }

    print_tree(root);
    fprintf(stderr, "heap used by the tree: %zu bytes\n", heap_used(heap));
    return 0;
}
#endif
