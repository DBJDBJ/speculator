/*
 html_nodes.c -- simple, well formed HTML to a node tree. C23.
 Arena, nodes and scanner come from xml_nodes.c, which must be in the same folder.

   gcc -std=c23 -Wall -Wextra -O2 html_nodes.c -o html_nodes   (GCC 13: -std=c2x)
   ./html_nodes < page.html

 Every non-void element must be closed. Omitted or crossed tags are errors, not repaired.
*/
#ifndef XML_NO_MAIN
#define XML_NO_MAIN
#endif
#include "xml_nodes.c"

/* ---------- names: ASCII case-insensitive ---------- */

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static bool same_name(view a, view b)
{
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i)
        if (lower(a.ptr[i]) != lower(b.ptr[i])) return false;
    return true;
}

bool html_is(view name, const char *what) { return same_name(name, (view){ what, strlen(what) }); }

static bool is_void(view name)
{
    static const char *const names[] = { "area", "base", "br", "col", "embed", "hr", "img",
                                         "input", "link", "meta", "source", "track", "wbr" };
    for (size_t i = 0; i < sizeof names / sizeof *names; ++i)
        if (html_is(name, names[i])) return true;
    return false;
}

/* ---------- entities ---------- */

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

/* as decode() for XML, but an unknown entity or a bare '&' stays as written */
static bool html_decode(parser *p, view raw, view *out)
{
    static const size_t longest = 12;         /* enough for "&#x10FFFF;" */
    *out = raw;
    if (raw.len == 0 || !memchr(raw.ptr, '&', raw.len)) return true;

    char *buf = arena_alloc(p->mem, raw.len, 1);
    if (!buf) return fail(p, "arena full");

    size_t n = 0;
    for (const char *s = raw.ptr, *end = raw.ptr + raw.len; s < end;) {
        if (*s == '&') {
            size_t      left = (size_t)(end - s);
            const char *semi = memchr(s, ';', left < longest ? left : longest);
            uint32_t    code = semi ? html_entity((view){ s + 1, (size_t)(semi - s - 1) }) : 0;
            if (code) { n += put_utf8(buf + n, code); s = semi + 1; continue; }
        }
        buf[n++] = *s++;
    }
    *out = (view){ buf, n };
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

static bool add_text(parser *p, xml_node *open, view raw, bool decoded)
{
    view text = raw;
    if (raw.len == 0) return true;
    if (decoded && !html_decode(p, raw, &text)) return false;
    xml_node *n = add_node(p, open, XML_TEXT);
    if (!n) return false;
    n->text = text;
    return true;
}

static bool html_text(parser *p, xml_node *open)
{
    const char *from  = p->cur;
    bool        blank = true;
    for (; p->cur < p->end && !at_markup(p); ++p->cur) blank = blank && is_space(*p->cur);
    if (open)  return add_text(p, open, (view){ from, (size_t)(p->cur - from) }, true);
    if (blank) return true;
    p->cur = from;
    return fail(p, "text outside the root element");
}

/* name | name=value | name='value' | name="value" */
static bool html_attrs(parser *p, xml_node *n)
{
    for (xml_attr **tail = &n->attrs;;) {
        skip_space(p);
        if (p->cur == p->end) return fail(p, "tag not closed");
        if (*p->cur == '>' || *p->cur == '/') return true;

        const char *from = p->cur;
        while (p->cur < p->end && !is_space(*p->cur) && !strchr("=/>\"'<", *p->cur)) ++p->cur;
        view name = { from, (size_t)(p->cur - from) }, raw = { "", 0 }, value;
        if (!name.len) return fail(p, "attribute name expected");
        for (xml_attr *a = n->attrs; a; a = a->next)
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
                raw = (view){ from, (size_t)(p->cur - from) };
                if (!raw.len) return fail(p, "attribute value expected");
            }
        }
        if (!html_decode(p, raw, &value)) return false;

        xml_attr *a = arena_new(p->mem, xml_attr);
        if (!a) return fail(p, "arena full");
        a->name  = name;
        a->value = value;
        *tail = a;
        tail  = &a->next;
    }
}

/* script, style, title, textarea: no tags inside, only text up to their own closing tag */
static bool html_raw(parser *p, xml_node *n, bool decoded)
{
    for (const char *from = p->cur; p->cur < p->end; ++p->cur) {
        const char *at = p->cur;
        if (!accept(p, "</")) continue;
        if ((size_t)(p->end - p->cur) >= n->name.len
            && same_name((view){ p->cur, n->name.len }, n->name)) {
            p->cur += n->name.len;
            skip_space(p);
            if (accept(p, ">")) return add_text(p, n, (view){ from, (size_t)(at - from) }, decoded);
        }
        p->cur = at;
    }
    return fail(p, "script, style, title or textarea not closed");
}

xml_result html_parse(view src, arena *mem)
{
    parser    p    = { src.ptr, src.ptr, src.ptr + src.len, mem, nullptr };
    xml_node *root = nullptr, *open = nullptr;   /* open: innermost unclosed element */
    view      v;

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
            else if (v.len < 7 || !html_is((view){ v.ptr, 7 }, "doctype")) fail(&p, "only <!DOCTYPE> expected");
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
            xml_node *n = add_node(&p, open, XML_ELEMENT);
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

    return (xml_result){ p.error ? nullptr : root, p.error, (size_t)(p.cur - p.beg) };
}

/* ---------- demo: print the tree of stdin, whitespace-only text left out ---------- */

#ifndef HTML_NO_MAIN
#define VIEW(v) (int)(v).len, (v).ptr

static bool is_blank(view v)
{
    for (size_t i = 0; i < v.len; ++i)
        if (!is_space(v.ptr[i])) return false;
    return true;
}

int main(void)
{
    static char text[1 << 20];
    static unsigned char memory[16 << 20];

    size_t len = fread(text, 1, sizeof text, stdin);
    if (len == sizeof text) { fputs("input too big\n", stderr); return 1; }

    arena      mem = { memory, sizeof memory, 0 };
    xml_result r   = html_parse((view){ text, len }, &mem);
    if (r.error) {
        size_t line = 1;
        for (size_t i = 0; i < r.offset; ++i) line += text[i] == '\n';
        fprintf(stderr, "line %zu: %s\n", line, r.error);
        return 1;
    }

    int depth = 0;
    for (const xml_node *n = r.root; n; n = xml_next(n, r.root, &depth)) {
        if (n->kind == XML_TEXT && is_blank(n->text)) continue;
        printf("%*s", depth * 2, "");
        if (n->kind == XML_TEXT) { printf("\"%.*s\"\n", VIEW(n->text)); continue; }
        printf("%.*s", VIEW(n->name));
        for (const xml_attr *a = n->attrs; a; a = a->next)
            printf(" [%.*s = %.*s]", VIEW(a->name), VIEW(a->value));
        putchar('\n');
    }
    fprintf(stderr, "arena: %zu bytes\n", mem.used);
}
#endif