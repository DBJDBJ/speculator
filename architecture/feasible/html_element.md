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
status: tbd
uid: 2026-12-26-html-element
---

# HTML element as a tagged union

- [HTML element as a tagged union](#html-element-as-a-tagged-union)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Roadmap](#roadmap)
  - [Consequences](#consequences)

## Decision and reason

Replace per-tag-name string dispatch with one type-delimited (tagged)
union, `HtmlElement`, declared in a new `include/HTML/html_element.h`,
together with its own result type, `Html_element_return_t`, built from
`dbj_result.h`'s existing `DBJ_MAKERESULT_DECL` for the handful of
operations that construct an `HtmlElement` from a tag name and its
attributes and can fail.

`HtmlElement` carries a `HtmlElementKind` enum tag and a payload
`union` holding only the fields a given kind actually needs. Every
place that currently branches on `tag->name` switches on that enum
instead, exhaustively, with no `default` case, so `-Wswitch-enum`
catches a kind nothing handles yet at compile time.

This is a decision to make this change, not a plan already carried
out: nothing under `src/` or `include/` has moved yet, and this is a
sizeable refactor (see [Roadmap](#roadmap)), not a drop-in one.

## Context

[`TagNode`](../../include/HTML/parser.h) is one flat struct shared by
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
[supported_markup.md](supported_markup.md) uids 23, 29, 30 — means
finding and editing several of these chains by hand, and nothing
catches one left unedited. The only place anything like a tag
taxonomy already exists is
[`DBJ_IS_VOID_TAG`](../../include/HTML/utils.h), and that only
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
        HE["HtmlElement\nkind: HtmlElementKind\nunion { img; svg; canvas; ... }"]
        HE --> X1["style.c: switch (kind), no default"]
        HE --> X2["selectors.c: switch (kind), no default"]
        HE --> X3["layout.c: switch (kind), no default"]
        HE --> X4["serialize.c: switch (kind), no default"]
    end
```

`include/HTML/html_element.h` holds:

- `enum : unsigned short HtmlElementKind { ... }` — one value per tag
  kind that needs special handling anywhere in the pipeline today
  (`img`, `svg`, `canvas`, the void tags, ...), plus one `GENERIC`
  value for every tag that falls through to the same default
  block/flow styling already — most tags, per `style.c`'s
  default-before-the-if/else-chain pattern (see
  [supported_markup.md](supported_markup.md) uid 31's note on `nav`,
  `header`, `footer`, `details`, `summary`).
- `typedef struct HtmlElement { HtmlElementKind kind; union { ... } }
  HtmlElement;` — the union has an arm only for kinds that carry extra
  data; `GENERIC` carries none.
- `DBJ_MAKERESULT_DECL(HtmlElement, HtmlElement)`, giving
  `Html_element_return_t` the same `DBJ_RESULT_OK` /
  `DBJ_RESULT_ERR` / `DBJ_RESULT_FATAL` shape every other result type
  in this codebase already uses.

`TagNode` keeps `name` (the tokenizer still reads raw text) but gains
one `HtmlElement element;`, built once when the tag is recognized;
every site in the eight files above switches on `element.kind`
instead of re-deriving the kind from `name` itself.

## Roadmap

Migrate one pipeline stage at a time, each kept buildable before the
next starts, rather than one large rewrite:

1. Add `html_element.h` and `Html_element_return_t`, unused by
   anything yet — compiles standalone.
2. Build the `HtmlElement` once per `TagNode`, in `buildDOM`
   ([parser.c](../../src/HTML/parser.c)), alongside the existing
   `name` string (both present, nothing downstream changed yet).
3. Migrate `CSS/style.c` first — it has the densest, most duplicated
   `tag->name` dispatch today — to switch on `element.kind`.
4. Migrate the remaining seven files, one at a time.
5. Only once every site is migrated: retire the `name`-string
   dispatch pattern. `name` itself stays (serialization, debugging,
   attribute lookups still want the raw tag text).

This AADR records the decision and the shape; it does not itself
schedule when the roadmap starts.

## Consequences

- A real refactor across eight files, not a contained addition —
  must land in the staged order above, not as one commit.
- Per-tag fields that today live unconditionally on every `TagNode`
  (`imagePixelWidth`, `imagePixelHeight`, `imageSurface`,
  `imageTexture`, ...) move into the union, so a `TagNode` for a tag
  that isn't `img`/`svg` no longer carries their weight.
- Adding a new specially-handled tag becomes: add one
  `HtmlElementKind` value and one union arm, then let
  `-Wswitch-enum` with `-Werror` point at every `switch` that now
  needs a case — instead of grepping for every existing
  `strcasecmp(tag->name, ...)` chain and hoping none were missed.
- No `default` case in any `switch` on `HtmlElementKind`, per this
  repo's core coding principles — a missing case is a build break,
  not a silent runtime fallthrough.
- Separate from, and does not block, the ongoing C23/`corelib`
  migration elsewhere in the codebase; needs its own sequencing once
  started, not bundled into unrelated feature work.

---

(c) 2026 by dbj@dbj.org | MIT license
