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
status: doing
uid: 2026-12-29-c23-html-headers
---

# C23 pass, over include/html

- [C23 pass, over include/html](#c23-pass-over-includehtml)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

## Roadmap

Five steps, smallest and most contained first, the cross-cutting rename
last, each kept buildable before the next starts:

1. Normalize every include guard in `include/html` to `#pragma once`.
2. Give `LayoutType` an explicit underlying type, and change the `int`
   flags that are really booleans (`fitContent`, `onlyOne`,
   `cssLengthHasNumericValue`'s return) to `bool`.
3. Rename `pictureFailed` to `picture_failed`; collapse the redundant
   `Html_element_return_t` alias onto `HtmlElementResult`.
4. Not viable, on inspection — see this step's table comment.
   `LayoutNode` cannot be safely turned into any kind of tagged union
   under the code as it stands today.
5. Rename every PascalCase/camelCase identifier these headers declare
   to `snake_case`, across `include/html` and the files in `src/` and
   `include/` that reference them.
6. `[[nodiscard]]` on every result/query-returning declaration where
   ignoring the return is always a bug; `[[unsequenced]]`/`[[reproducible]]`
   tried on the purest of those and dropped — see this step's comment.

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
| 1 | `#pragma once` everywhere | <b class="dbj_done"></b> | `formatting.h`, `html_element.h`, `layout.h`, `parser.h`, `utils.h` dropped their `#ifndef`/`#define`/`#endif` guards, matching `dom_node.h`; no identifier changes; `make` rebuilds clean, no ripple outside this directory |
| 2 | enum underlying type + `bool` flags | <b class="dbj_done"></b> | `LayoutType` got `: unsigned char` (`layout.h`), matching `dom_kind`, `HtmlElementEnum` and `SerializeErrorCode`; `BFCLayout`'s `fitContent`/`onlyOne`, `FlexLayout`/`GridLayout`'s `fitContent`, and `cssLengthHasNumericValue`'s return type (`layout.h`, `formatting.h`) are now `bool`; the same flag threads through `layout.c`'s static `layoutContent`/`layoutBlock` (plus its local `fit` variable) and `flex_layout.c`'s static `layoutFlexRow`/`layoutFlexColumn` (`intrinsicWidth`), since they pass the value straight through; every call site that passed `0`/`1` for these now passes `false`/`true`; `make` rebuilds clean, no new warnings. `CSS/parser.h`'s unrelated `Styles.fitContent` (a CSS fit-content style flag, same name, different field) is untouched — out of scope, CSS/ isn't this AADR's directory |
| 3 | `picture_failed` + one result alias | <b class="dbj_done"></b> | `constexpr int pictureFailed` (`html_element.h`) renamed `picture_failed`, plus its 3 call sites (`src/browser/pictures.c`, `src/html/parser.c`, `src/CSS/style.c`); `Html_element_return_t` dropped in favour of `HtmlElementResult` everywhere (`html_element.h`'s declaration, `dom_node.h`'s use, `html_element.c`'s definition); `make` rebuilds clean |
| 4 | `LayoutNode`: not viable | <b class="dbj_none"></b> | not done, on purpose, after two rounds of inspection: (1) `measureWidth`/`settleItem`/`finishItem`/`stretchItem` (`flex_layout.c`) and the grid `area`/`areaWidth`/`tracks` fields are keyed by "is this node a flex/grid item," which can be a `LAYOUT_BOX` *or* an anonymous `LAYOUT_RUN`, not by `type` — so a `LAYOUT_BOX`-only union arm would make them unreachable whenever the item is a `RUN`; (2) even the smaller fallback — unioning only the genuinely `LAYOUT_RUN`-exclusive `lines`/`lastLine` with `LAYOUT_BOX`'s `tracks` (the one other field pair that looked type-exclusive) — fails too: `moveLayout` (`src/html/layout.c`) reads `node->lines` on *every* node type while walking a moved subtree, not just `LAYOUT_RUN`, relying on it being `nullptr` for every other type; overlapping it with `tracks`'s real integers would make that generic read misinterpret live data as a pointer and crash. Fixing this needs type-guarding `moveLayout` and `layoutPage`'s `measured`/`settled` reset first — a separate, riskier change, out of scope here; status stays `none`, not `tbd`, until that groundwork is a decision of its own |
| 5 | snake_case rename | <b class="dbj_done"></b> | every PascalCase type (`HtmlElement`→`html_element`, `HtmlElementEnum`→`html_element_enum`, `TextLook`→`text_look`, `Text`→`text_word`, `LayoutNode`→`layout_node`, `PositionedWord`→`positioned_word`, `LineNode`→`line_node`, `LayoutType`→`layout_type`, `GridSpan`→`grid_span`, `Layout`→`layout_rect`, `SerializedHtmlPtr`→`serialized_html_ptr`, `SerializeErrorCode`→`serialize_error_code`) and camelCase function (`tagLengthPx`, `boxLengthPx`, `borderPx`, `boxInset`, `boxHeight`, `boxContentHeight`, `setBoxHeight`, `layoutRun`, `boxHasOwnWidth`, `boxContentWidth`, `boxClampWidth`, `hasPercent`, `cssLengthHasNumericValue`, `IFCLayout`, `layoutInlineBox`, `moveLayout`, `translateBoxes`, `FlexLayout`, `GridLayout`, `tagLengthOf`, `boxHasNaturalSize`, `horizontalMargins`, `verticalMargins`, `measureWidth`, `settleItem`, `stretchItem`, `finishItem`, `moveItem`, `justifyStart`, `alignOffset`, `buildLayout`, `layoutPage`, `freeLayout`, `clearLayoutLines`, `BFCLayout`, `printLayoutTree`, `isOpen`, `detailsOf`, `toggleDetails`, `freeText`, `dropStaleTexts`, `renderLayout`, `renderPageBackground`, `htmlElementFromName`, `freePage`, `createDOM`, `fitPage`, `restylePage`, `serializeParsedHTML`) renamed to `snake_case`, via word-boundary `sed` across `include/html` and 18 files in `src/`/`include/` that reference them (2 more than the Context section's original 15-file count, found once step 5 actually ran: `include/browser/tabs.h`, `include/renderer/renderer.h`, `src/html/serialize.c`); `DBJ_MAKERESULT_DECL`'s `Name_` codegen seam for `HtmlElementResult`/`SerializedHtmlPtrResult` deliberately kept PascalCase (`DBJ_MAKERESULT_DECL(HtmlElement, html_element)`), with a `html_element_result`/`serialized_html_ptr_result` snake_case alias added, matching `dom_node.h`'s own `DomResult`/`dom_result` precedent; two deliberate exceptions left un-renamed: `src/html/layout_tree.c`'s `"<Text: %.*s>"` debug-tree label (a human-readable tag, not the type) and `include/CSS/values.h`'s unrelated comment use of the English word "Text"; `SCREAMING_SNAKE` enum constants and macros stayed untouched, as scoped; `make` rebuilds with zero warnings, binary launches without crashing |
| 6 | C23 attributes | <b class="dbj_done"></b> | `[[nodiscard]]` added to every declaration whose return must not be silently dropped: `dom_node.h`'s `slice_*` helpers, `html_element_make`/`dom_attr_find`/`dom_put_utf8`/`dom_parse`; `html_element.h`'s `html_element_from_name`; `parser.h`'s `serialize_parsed_html`; `layout.h`'s `is_open`/`details_of`; most of `formatting.h`'s query functions, including `flex_layout`/`grid_layout`/`ifc_layout` (impure, but still wrong to ignore their returned size); first tried stacking `[[unsequenced]]` on the pure value-in/value-out helpers (`slice_make`, `has_percent`, `align_offset`, ...) and `[[reproducible]]` on the pure pointer-reading queries (`tag_length_px`, `is_open`, `dom_attr_find`, ...), but gcc-15 rejects both with "standard attribute can only be applied to function declarators" wherever placed — confirms the `html_element.md` worked example's own caveat ("I'm least sure GCC 15 accepts `[[unsequenced]]`... drop it and keep `[[nodiscard]]`"); dropped both, kept `[[nodiscard]]` only; `[[deprecated]]`/`[[noreturn]]`/`[[fallthrough]]`/`[[maybe_unused]]` don't fit anything declared here; `make` rebuilds with zero warnings, binary still launches |

## Decision and reason

Bring `include/html` in line with this repo's
[core coding principles](../../../../CLAUDE.md#core-coding-principles):
uniform `#pragma once` guards, explicit enum underlying types, `bool`
rather than `int` for flags, a real tagged union for `LayoutNode`
instead of one flat struct carrying every variant's fields, and —
DBJ's own stated preference — `snake_case` identifiers throughout,
never `PascalCase` or `camelCase`.

`dom_node.h` already meets this bar: `nullptr`, `constexpr`, `enum :
unsigned char`, `#pragma once`, `snake_case` types and functions, and
the one array parameter it declares in the required `const char
ptr[static len]` form. The rest of `include/html` predates it and
still carries the inherited capitalized style this decision retires.

`dbj_result.h`'s tagged-union result pattern
(`DBJ_MAKERESULT_DECL`/`dom_result`/`HtmlElementResult`/`SerializedHtmlPtrResult`)
and the array-parameter `static` form are both already in place here
and need no further change; this AADR covers what is left.

## Context

Grepping `include/html`'s six headers finds the inherited style still
dominates outside `dom_node.h`:

```
$ grep -n "nullptr\|constexpr\|typeof\|_BitInt\|\[\[.*\]\]\|static .*\[\|defer\b" include/html/*.h
dom_node.h:33:...char ptr[static len]...
dom_node.h:96,101,106,155,157:  nullptr
html_element.h:96: constexpr int pictureFailed = -1;
layout.h:77,108:   nullptr
```

One `constexpr`, a handful of `nullptr`, one `static`-form array
parameter — all in `dom_node.h` or alongside it. `defer` doesn't apply
to these files at all: they are declarations only, with the function
bodies living in `src/html/*.c`; a `defer` pass belongs there, in its
own later AADR, not in this header-level one.

The rename in step 5 is the one step that isn't contained to this
directory. These headers' identifiers are consumed broadly:

```
$ grep -rlE "LayoutNode|HtmlElement|PositionedWord|LineNode|GridSpan|FlexLayout|GridLayout|IFCLayout|layoutRun|boxLengthPx|BFCLayout" \
    --include=*.c --include=*.h src include | wc -l
15
```

Fifteen files outside `include/html` reference these names, which is
why it is its own last step rather than bundled into the earlier,
self-contained ones: a rename this wide needs its own commit so the
diff stays reviewable, same reasoning as
[html_element.md](../html_element/html_element.md)'s staged migration
of `tag->name` dispatch to `element.enum_`.

`LayoutNode` (`layout.h`) looks like it is missing a tagged union: it
carries a `LayoutType type` tag, but every field for every variant —
box, run, text, break, marker — sits flat on the one struct, unlike
`dom_node`'s `kind` + real `union`. It stays that way. Unlike
`dom_node`'s clean element/text split, the flatness here is load-bearing,
not just inherited style — see step 4's table comment: the fields that
look variant-specific are either shared across two different `type`
values at runtime (`measured`/`settled`/`area`/`tracks`, used by
whichever node is a flex/grid item — a `LAYOUT_BOX` or an anonymous
`LAYOUT_RUN`), or read unconditionally across every type by code that
never checks `type` first (`moveLayout`'s walk over `->lines`,
`layoutPage`'s `measured`/`settled` reset). Neither pattern survives
being moved into a union.

## Architecture

```mermaid
flowchart TB
    subgraph current["Current: mixed guard style"]
        DN["dom_node.h\npragma once, snake_case,\nnullptr/constexpr"]
        OTHER["formatting.h / html_element.h /\nlayout.h / parser.h / utils.h\nifndef guards, PascalCase/camelCase"]
    end

    subgraph proposed["Proposed: one style throughout"]
        ALL["every header: pragma once,\nsnake_case types and functions"]
    end

    LN["LayoutNode: stays one flat struct --\nstep 4 found no safe union split"]

    OTHER -->|step 1, 5| ALL
    DN -->|already there| ALL
```

## Consequences

- Step 5 touches 15 files outside `include/html` — the largest,
  cross-cutting step, sequenced last so the earlier, contained steps
  land and build independently first.
- Step 4 is marked `none`, not done: `LayoutNode` stays a flat struct.
  Principle #2 (tagged unions) does not apply cleanly to every struct
  in this codebase, and forcing it here would trade a readable flat
  struct for a union that is unsafe under the code's existing generic
  sweeps (`moveLayout`, `layoutPage`) unless those are reworked first
  — a separate decision, not assumed by this AADR.
- No `default` case is added to any new switch on `LayoutType`, per
  this repo's core coding principles — a variant nothing handles is a
  build break (`-Wswitch-enum`), not a silent fallthrough.
- `SCREAMING_SNAKE` enum constants and macros are explicitly out of
  scope for the rename (step 5) — only `PascalCase`/`camelCase`
  identifiers change case. If DBJ wants those lowercased too, that's a
  separate decision, not assumed here.
- `defer` is out of scope entirely: these are header declarations, and
  the function bodies that would use `defer` live in `src/html/*.c`,
  covered by a later AADR once this one lands.

---

(c) 2026 by dbj@dbj.org | MIT license
