---
version: 0.1
author: dbj@dbj.org
description: Application Architecture Decision Record
statuses:
# tbd == To Be Decided
  - tbd
  - doing
  - done
# "not started", or "skip it for now"
  - none
# This AADR
status: done
uid: 2026-12-26-html-element
---

<h1> HTML element as a tagged union </h1>

## Roadmap

Migrate one pipeline stage at a time, each kept buildable before the
next starts, rather than one large rewrite:

1. Add `html_element.h` and `Html_element_return_t`, unused by
   anything yet — compiles standalone.
2. Build the `HtmlElement` once per `TagNode`, in `buildDOM`
   ([parser.c](../../../../src/HTML/parser.c)), alongside the existing
   `name` string (both present, nothing downstream changed yet).
3. Migrate `CSS/style.c` first — it has the densest, most duplicated
   `tag->name` dispatch today — to switch on `element.kind`.
4. Migrate the remaining seven files, one at a time.
5. Only once every site is migrated: retire the `name`-string
   dispatch pattern. `name` itself stays (serialization, debugging,
   attribute lookups still want the raw tag text).

Status column uses the shared markup and colours from
[dbj_statuses.md](../../../dbj_statuses.md). Every step starts `t.b.d.`;
this table, not the prose above, is the record of progress.

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | step | status | comment |
|---|---|---|---|
| 1 | Add `html_element.h` and `Html_element_return_t`, unused by anything yet | <b class="dbj_done"></b> | `include/HTML/html_element.h` + `src/HTML/html_element.c`: `HtmlElementEnum`, `HtmlElement`, both `static_assert`s, `Html_element_return_t`, `htmlElementFromName()`, and `HtmlTagName` (`dbj_str.h`'s `DEFINE_DBJSTR_TYPE`, now carrying its own `size_` field — a change made to `dbj_str.h` itself, and propagated to its other users, `dbj_hash_key.h` and `dbj_hash_string.h`) for the name table; compiles standalone, nothing calls it yet |
| 2 | Build the `HtmlElement` once per `TagNode`, in `buildDOM` | <b class="dbj_done"></b> | `TagNode` gains `HtmlElement element;` ([parser.h](../../../../include/HTML/parser.h)); `buildDOM` ([parser.c](../../../../src/HTML/parser.c)) calls `htmlElementFromName(tag->name)` right after `parseTag`, for every tag including text nodes (which leave it at `HTML_ELEMENT_UNKNOWN`, same as any unrecognized tag); `name` untouched, nothing downstream reads `element` yet; verified with a temporary log dump against `box_model.html` (`div`→`UNKNOWN`, `img`→`IMG`, `svg`→`SVG`, `canvas`→`CANVAS`, `!DOCTYPE`→`DOCTYPE`, ...) |
| 3 | Migrate `CSS/style.c` to switch on `element.kind` | <b class="dbj_done"></b> | the 27-branch `tag->name` `if`/`else if` chain in `parseStyle` ([style.c](../../../../src/CSS/style.c)) replaced by one `switch (tag->element.enum_)`, no `default`, every `HtmlElementEnum` value a case (grouped tags, e.g. `b`/`strong`, keep one shared case body via fallthrough); confirmed exhaustive with a standalone `-Wswitch-enum -Werror` compile (the main `Makefile` doesn't pass that flag); verified with a temporary log dump of the resulting computed style against the bundled test pages -- `h1`/`h2` font sizes, `canvas`/`svg` intrinsic sizing, `img`'s placeholder fallback, and plain tags' defaults all unchanged |
| 4 | Migrate the remaining seven files, one at a time | <b class="dbj_done"></b> | five files had genuine `tag->name` kind-dispatch migrated to `tag->element.enum_`: [page.c](../../../../src/renderer/page.c) (hover-link check), [layout.c](../../../../src/HTML/layout.c) (`br` line-break), [events.c](../../../../src/browser/events.c) (two link-hit-test sites), [parser.c](../../../../src/HTML/parser.c) (`collectStylesheet`, `collectImageSize`, `collectInlineSvgContent`, `updateTitle`), [serialize.c](../../../../src/HTML/serialize.c) (`isLinkedStylesheet`, `isStylesheetLink`, `hasChildNamed`→`hasChildElement`, `containsTagNamed`→`containsTagElement`, and `appendParsedElement`/`serializeParsedHTML`'s `style`/`html`/`head`/`body` checks); two listed files turned out to have no migration target and were deliberately left as-is: `CSS/selectors.c`'s `applyCSOMtoDOM` and `CSS/parser.c`'s duplicate-block merge compare a DOM tag's name against arbitrary CSS selector/rule text, not a fixed `HtmlElementEnum` kind, so collapsing many distinct names to one `UNKNOWN` case would wrongly match unrelated tags; `parser.c`'s `closingParent` (matching a closing tag to the right open-tag stack frame) has the same problem, as does `serialize.c`'s generic `name[0] == '!'` doctype-style check, which is already more general than one enum value; confirmed with a non-trivial end-to-end test of the real `Ctrl+Shift+C` → `serializeParsedHTML` pipeline against both a fully-wrapped page (`flex_layout.html`) and a wrapper-less fragment page -- the fragment run surfaced a pre-existing, unrelated `buildDOM` defect (a root-level `<title>` with no enclosing `<head>`/`<html>` swallows its following siblings as children), confirmed via `git stash`/rebuild-at-step-2/re-run/`git stash pop` to reproduce byte-for-byte identically before this migration existed, so it's flagged here, not fixed, and not a regression |
| 5 | Retire the `name`-string dispatch pattern | <b class="dbj_done"></b> | re-ran the Context section's `grep -rn 'strcasecmp(.*->name\|strcmp(.*->name'` across `src/`/`include/` after step 4: the only hits left are the three already-excluded sites (`CSS/selectors.c`'s `applyCSOMtoDOM`, `CSS/parser.c`'s duplicate-block merge, `parser.c`'s `closingParent`), confirming no tag-kind dispatch via `tag->name` string comparison remains anywhere; `serialize.c`'s generic `name[0] == '!'` check and the separate `DBJ_IS_VOID_TAG` macro are unchanged, as decided in step 4; `name` itself stays on `TagNode` for these, plus serialization and attribute lookups |

- [HTML element as a tagged union](#html-element-as-a-tagged-union)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)
- [DBJ Synopsis](#dbj-synopsis)

## Decision and reason

Replace per-tag-name string dispatch with one type-delimited (tagged)
union, `HtmlElement`, declared in a new `include/HTML/html_element.h`,
together with its own result type, `Html_element_return_t`, built from
`dbj_result.h`'s existing `DBJ_MAKERESULT_DECL` for the handful of
operations that construct an `HtmlElement` from a tag name and its
attributes and can fail.

`HtmlElement` carries a `HtmlElementEnum` enum tag and a payload
`union` holding only the fields a given kind actually needs. Every
place that currently branches on `tag->name` switches on that enum
instead, exhaustively, with no `default` case, so `-Wswitch-enum`
catches a kind nothing handles yet at compile time.

This is a decision to make this change, not a plan already carried
out: nothing under `src/` or `include/` has moved yet, and this is a
sizeable refactor (see [Roadmap](#roadmap)), not a drop-in one.

## Context

[`TagNode`](../../../../include/HTML/parser.h) is one flat struct shared by
every tag: identity is a runtime `char *name` string, and every
tag-specific field any tag might ever need lives on the struct
regardless of which tag it is — `attr_href`, `attr_id`, `attr_class`,
`attr_style`, and, from this session's work, `imagePixelWidth`,
`imagePixelHeight`, `imageSurface`, `imageTexture` for `img`/`svg`
alone.

Dispatch on tag identity is ad hoc and duplicated, not centralized:

```
$ grep -rn 'strcasecmp(tag->name\|strcasecmp(ptr->tag->name\|strcmp(tag->name' src/ include/ | wc -l
33
$ grep -rln 'strcasecmp(tag->name\|strcasecmp(.*->name' src/ include/
src/renderer/page.c
src/CSS/style.c
src/CSS/selectors.c
src/browser/events.c
src/HTML/layout.c
src/HTML/serialize.c
src/CSS/parser.c
src/HTML/parser.c
```

Eight files, 33 call sites, each its own `if`/`else if` chain on the
same string. Adding or changing a tag's behavior — this session's
`img`/`svg` bounding-box and content rendering,
[supported_markup.md](../supported_markup/supported_markup.md) uids 23, 29, 30 — means
finding and editing several of these chains by hand, and nothing
catches one left unedited. The only place anything like a tag
taxonomy already exists is
[`DBJ_IS_VOID_TAG`](../../../../include/HTML/utils.h), and that only
answers one narrow question (is this tag void), not "what kind of tag
is this" or "what data does this kind legitimately carry."

## Architecture

```mermaid
flowchart TB
    subgraph current["Current: one flat TagNode, ad hoc dispatch"]
        TN["TagNode\nname: char*\n(every tag's fields, always present)"]
        TN --> S1["style.c: if/else on tag->name"]
        TN --> S2["selectors.c: if/else on tag->name"]
        TN --> S3["layout.c: if/else on tag->name"]
        TN --> S4["serialize.c: if/else on tag->name"]
        TN --> S5["...4 more files, same pattern"]
    end

    subgraph proposed["Proposed: tagged union, exhaustive switch"]
        HE["HtmlElement\nkind: HtmlElementEnum\nunion { img; svg; canvas; ... }"]
        HE --> X1["style.c: switch (kind), no default"]
        HE --> X2["selectors.c: switch (kind), no default"]
        HE --> X3["layout.c: switch (kind), no default"]
        HE --> X4["serialize.c: switch (kind), no default"]
    end
```

`include/HTML/html_element.h` holds:

- `enum : unsigned short HtmlElementEnum { ... }` — one value per tag
  kind that needs special handling anywhere in the pipeline today
  (`img`, `svg`, `canvas`, the void tags, ...), plus one `UNKNOWN`
  value for every tag that falls through to the same default
  block/flow styling already — most tags, per `style.c`'s
  default-before-the-if/else-chain pattern (see
  [supported_markup.md](../supported_markup/supported_markup.md) uid 31's note on `nav`,
  `header`, `footer`, `details`, `summary`).
- `typedef struct HtmlElement { HtmlElementEnum kind; union { ... } }
  HtmlElement;` — the union has an arm only for kinds that carry extra
  data; `UNKNOWN` carries none.
- `DBJ_MAKERESULT_DECL(HtmlElement, HtmlElement)`, giving
  `Html_element_return_t` the same `DBJ_RESULT_OK` /
  `DBJ_RESULT_ERR` / `DBJ_RESULT_FATAL` shape every other result type
  in this codebase already uses.
- A `static_assert` on `HtmlElementEnum`'s underlying size and on
  `sizeof(HtmlElement)`, the same compile-time size pin the worked
  example below (`DBJ Synopsis`) puts on `html_kind` and `str256`, and
  the same pattern already used for `DBJ_HASHMAP_SLOTS` in
  [`dbj_make_hashmap.h`](../../../../corelib/dbj_hashmap/dbj_make_hashmap.h)
  — so a union arm that quietly grows past what every `TagNode` should
  pay for is a build break, caught at the declaration, not found later
  by measuring.

`TagNode` keeps `name` (the tokenizer still reads raw text) but gains
one `HtmlElement element;`, built once when the tag is recognized;
every site in the eight files above switches on `element.kind`
instead of re-deriving the kind from `name` itself.

## Consequences

- A real refactor across eight files, not a contained addition —
  must land in the staged order above, not as one commit.
- Per-tag fields that today live unconditionally on every `TagNode`
  (`imagePixelWidth`, `imagePixelHeight`, `imageSurface`,
  `imageTexture`, ...) move into the union, so a `TagNode` for a tag
  that isn't `img`/`svg` no longer carries their weight.
- Adding a new specially-handled tag becomes: add one
  `HtmlElementEnum` value and one union arm, then let
  `-Wswitch-enum` with `-Werror` point at every `switch` that now
  needs a case — instead of grepping for every existing
  `strcasecmp(tag->name, ...)` chain and hoping none were missed.
- No `default` case in any `switch` on `HtmlElementEnum`, per this
  repo's core coding principles — a missing case is a build break,
  not a silent runtime fallthrough.
- Separate from, and does not block, the ongoing C23/`corelib`
  migration elsewhere in the codebase; needs its own sequencing once
  started, not bundled into unrelated feature work.


# DBJ Synopsis

This version uses the C23 features that do real work here:

```c
// html_node.c — gcc-15 -std=c23 -Wall -Wextra -Werror html_node.c
#if !__has_include("dbj_str.h")                 // C23: __has_include
#error "dbj_str.h not found"
#endif

#include <stdint.h>
#include <stddef.h>                            // unreachable()
#include <stdio.h>
#include "dbj_str.h"

constexpr size_t STR_SZ = 256;                 // C23: constexpr object
DEFINE_DBJSTR_TYPE(str256, STR_SZ)
static_assert(sizeof(str256) == STR_SZ);       // C23: keyword, no message

/* C23: storage class in compound literal — one static 256-byte buffer per call site */
#define S256(lit) str256_create((static const unsigned char[STR_SZ]){ lit })
// pay attention to this essential macro
#define CSTR(s)   ((const char *)(s).data)
#define countof(a) (sizeof(a) / sizeof((a)[0]))

typedef enum html_kind : uint8_t {             // C23: fixed underlying type
    HTML_ELEMENT = 0,
    HTML_TEXT,
    HTML_COMMENT,
} html_kind;

static_assert(sizeof(html_kind) == 1);

typedef struct html_attr { str256 name, value; } html_attr;

typedef struct html_node html_node;

struct html_node {
    html_kind kind;
    union {
        struct {
            str256           tag;
            const html_attr *attrs;    size_t attr_count;
            const html_node *children; size_t child_count;
        } element;
        struct { str256 text; } text;
        struct { str256 text; } comment;
    };
};

/* C23: [[nodiscard]], [[unsequenced]] (pure, no side effects) */
[[nodiscard, unsequenced]] static inline html_node
html_element(str256 tag,
             const html_attr *attrs, size_t na,
             const html_node *kids,  size_t nk)
{
    return (html_node){ .kind = HTML_ELEMENT,
        .element = { tag, attrs, na, kids, nk } };
}

[[nodiscard, unsequenced]] static inline html_node html_text(str256 s)
{ return (html_node){ .kind = HTML_TEXT, .text = { s } }; }

[[nodiscard, unsequenced]] static inline html_node html_comment(str256 s)
{ return (html_node){ .kind = HTML_COMMENT, .comment = { s } }; }

/* n[static 1]: caller must pass non-null */
static void html_print(const html_node n[static 1], FILE *out)
{
    switch (n->kind) {                         // no default: -Wswitch checks exhaustiveness
    case HTML_ELEMENT:
        fprintf(out, "<%s", CSTR(n->element.tag));
        for (size_t i = 0; i < n->element.attr_count; ++i)
            fprintf(out, " %s=\"%s\"",
                    CSTR(n->element.attrs[i].name),
                    CSTR(n->element.attrs[i].value));
        fputc('>', out);
        for (size_t i = 0; i < n->element.child_count; ++i)
            html_print(&n->element.children[i], out);
        fprintf(out, "</%s>", CSTR(n->element.tag));
        return;
    case HTML_TEXT:
        fputs(CSTR(n->text.text), out);
        return;
    case HTML_COMMENT:
        fprintf(out, "<!--%s-->", CSTR(n->comment.text));
        return;
    }
    unreachable();                             // C23: <stddef.h>
}

int main(void)
{
    /* C23: u8"" literals are unsigned char — same as dbjs_tr data */
    const html_attr attrs[] = { { S256(u8"class"), S256(u8"greeting") } };
    const html_node kids[]  = { html_text(S256(u8"Hello")),
                                html_comment(S256(u8" note ")) };
    const html_node body[]  = { html_element(S256(u8"p"),
                                    attrs, countof(attrs),
                                    kids,  countof(kids)) };

    const auto div = html_element(S256(u8"div"),          // C23: auto
                                  nullptr, 0,             // C23: nullptr
                                  body, countof(body));

    html_print(&div, stdout); // <div><p class="greeting">Hello<!-- note --></p></div>
    putchar('\n');
}
```

**C23 features used:** `__has_include`, `constexpr` objects, `static_assert` without a message, an enum with a fixed underlying type, the `[[nodiscard]]` and `[[unsequenced]]` attributes, a storage-class specifier inside a compound literal, `u8""` literals as `unsigned char`, `auto` type inference, `nullptr` and `unreachable()`.

**Left out because they add nothing here:**
- `#embed`, `_BitInt`, `<stdbit.h>`, `<stdckdint.h>` and `typeof`
- `defer`, which GCC 15 doesn't have
- `_Countof`, which is C2y and arrives in GCC 16

**Things to check when you compile:**
- `static` inside `S256` means each call site has one fixed buffer. That's fine here because `str256_create` copies the bytes out.
- I'm least sure that GCC 15 accepts `[[unsequenced]]`. If it complains, drop that attribute and keep `[[nodiscard]]`.

I haven't compiled this here.



---



(c) 2026 by dbj@dbj.org | MIT license
