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
uid: 2026-12-29-c23-src-html
---

# C23 pass, over src/html

- [C23 pass, over src/html](#c23-pass-over-srchtml)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

## Roadmap

The largest directory this series has reached: 3,676 lines across 9
files. Every AADR before this one (`html_part.md`, `css_part.md`,
`renderer_part.md`, `browser_part.md`, `utils_part.md`) renamed
identifiers declared in a header; `src/` only changed as ripple —
the static, file-local helpers inside each `.c` file were never in
scope, because nothing declared them anywhere else. This is the first
pass that reaches those helpers directly: 91 camelCase static
functions, 6 file-local `PascalCase` types, one file-local global
array.

Rather than one steps table for all nine files, this AADR splits along
[the_pipeline.md](../../../logic/the_pipeline/the_pipeline.md)'s own
stage boundaries — the grouping the files already fall into by what
each one does in the page pipeline — and gives each group its own
detail document, covering whichever of the four usual categories
(`bool` flags, enum underlying types, the `snake_case` rename,
`[[nodiscard]]`) actually apply to it:

| uid | group | files | pipeline stage | detail doc | status | comment |
|---|---|---|---|---|---|---|
| 1 | parse | `dom_parse.c`, `html_element.c` | 2: Parse (bytes → DOM tree) | [parse.md](parse.md) | <b class="dbj_done"></b> | enum underlying type, two renamed functions, element-lookup table renamed; one stray cross-file comment caught |
| 2 | pipeline | `parser.c` | 1/3: fetch resources, apply styles, drive create/restyle/fit/free | [pipeline.md](pipeline.md) | <b class="dbj_done"></b> | 9 renames; `update_media` kept plain `int`-return-as-bool's attribute off — a real ignore call site turned up building it |
| 3 | layout_tree | `layout_tree.c` | 4: Build layout tree | [layout_tree.md](layout_tree.md) | <b class="dbj_done"></b> | 7 renames, mostly predicates; clean throughout |
| 4 | box_layout | `layout.c` | 5: Flow — shared box-model math | [box_layout.md](box_layout.md) | <b class="dbj_done"></b> | 18 renames; `NaturalSize`→`natural_size_t` collision resolved; one stray cross-file comment caught |
| 5 | inline_layout | `inline_layout.c` | 5: Flow — text/inline runs | [inline_layout.md](inline_layout.md) | <b class="dbj_done"></b> | 14 renames; `Extent`→`extent_t` collision resolved; one stray cross-file comment caught |
| 6 | flex_grid_layout | `flex_layout.c`, `grid_layout.c` | 5: Flow — the flex and grid algorithms | [flex_grid_layout.md](flex_grid_layout.md) | <b class="dbj_done"></b> | 30 renames; `Track`→`track_t` collision resolved; one prose exception (`"Track"` the CSS term) reverted; `track_length` kept plain — a real ignore call site turned up building it |
| 7 | serialize | `serialize.c` | outside the pipeline — the Ctrl+Shift+C copy-HTML feature | [serialize.md](serialize.md) | <b class="dbj_done"></b> | 10 renames, one file-local type, and this pass's only `bool` step: 10 functions and 4 locals, all clean |

Status column uses the shared markup and colours from
[dbj_statuses.md](../../../../dbj_statuses.md). This table, and each
detail document's own, are the record of progress — not the prose
above.

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

## Decision and reason

Bring `src/html` in line with this repo's
[core coding principles](../../../../../CLAUDE.md#core-coding-principles),
the same bar every AADR in this series has set — `bool` rather than
`int` for flags, an explicit underlying type on every enum,
`snake_case` identifiers, and `[[nodiscard]]` wherever ignoring a
result is always a bug — applied for the first time to the file-local
helpers a header-only pass can never see.

Three naming collisions turned up in this one directory — more than
the rest of the series combined (`browser_part.md`'s `Tab`,
`utils_part.md`'s `DbjConfig`). All three are the same shape, and all
three get the same resolution already settled on: **when a type's own
case-fold would land on an identifier already in use in its file, the
type takes the `_t` suffix; the identifier it collided with keeps its
spelling.**

| type | collides with | resolution |
|---|---|---|
| `Track` (`grid_layout.c`) | local `Track *track` | `track_t`; `track` unchanged |
| `Extent` (`inline_layout.c`) | local `Extent extent` | `extent_t`; `extent` unchanged |
| `NaturalSize` (`layout.c`) | function `naturalSize` | `natural_size_t`; function becomes `natural_size` |

The third is a slightly different shape — the collision is with a
*function*, not a variable — but the same rule resolves it the same
way: the type is the one that changes shape, the plain word is the one
that gets to stay plain.

`defer` is already pervasive across this directory (`grid_layout.c`,
`inline_layout.c`, `parser.c`, `serialize.c` all use it for cleanup on
every exit path already) — no gap found worth a step of its own, same
"already done" finding `css_part.md` made for tagged unions.

This pass is naming, types and attributes only. The open question in
[layout_rethink.md](../../../logic/layout-rethink/layout_rethink.md) —
whether `layout_node` itself should become a tagged union — is
untouched here; `layout_tree.c` and `layout.c` are exactly the files
that question is about, but renaming their helpers does not answer it.

## Context

91 camelCase static functions, by file:

```
$ for f in dom_parse.c flex_layout.c grid_layout.c html_element.c inline_layout.c layout.c layout_tree.c parser.c serialize.c; do
    count=$(grep -oE '^static\s+[A-Za-z_][A-Za-z0-9_ *]*\s+\*?([a-zA-Z_][a-zA-Z0-9_]*)\(' "$f" \
      | sed -E 's/.*[ *]([a-zA-Z_][a-zA-Z0-9_]*)\($/\1/' | grep -cE '^[a-z][a-zA-Z0-9]*[A-Z]')
    echo "$f: $count"
  done
dom_parse.c: 2
flex_layout.c: 14
grid_layout.c: 16
html_element.c: 0
inline_layout.c: 14
layout.c: 18
layout_tree.c: 7
parser.c: 9
serialize.c: 11
```

(`serialize.c`'s 11 is 10 distinct names — `appendParsedNode` has a
forward declaration and a definition, both camelCase, one rename
covers both.)

The three collisions:

```
$ grep -n "Track \*track" grid_layout.c
239:            Track *track = &tracks[i];
256:            Track *track = &tracks[i];

$ grep -n "Extent extent" inline_layout.c
437:        Extent extent = itemExtent(item);

$ grep -n "NaturalSize\|naturalSize" layout.c
213:} NaturalSize;
215:static bool naturalSize(const dom_node *tag, NaturalSize *size)
```

`defer` already in use:

```
$ grep -n "defer {" *.c
grid_layout.c:390:    defer { DBJ_FREE(columns); }
inline_layout.c:261:    defer { dbj_ttf_unlock(); }
inline_layout.c:267:    defer { TTF_CloseFont(font); }
inline_layout.c:269:    defer { if (ruler) TTF_CloseFont(ruler); }
parser.c:96:        defer { DBJ_FREE(url); }
parser.c:105:                defer { DBJ_FREE(hrefText); }
parser.c:121:        defer { DBJ_FREE(fetched); }
parser.c:188:    defer { DBJ_FREE(text); }
parser.c:197:    defer { dbj_ttf_lock(); TTF_CloseFont(font); dbj_ttf_unlock(); }
parser.c:214:    defer { if (fallback) { dbj_ttf_lock(); TTF_CloseFont(fallback); dbj_ttf_unlock(); } }
serialize.c:103:    defer { DBJ_FREE(ordered); }
serialize.c:221:    defer { if (!ok) DBJ_FREE(buffer.data); }
```

Array parameters are already fully compliant with the `static`+
size-expression rule everywhere in this directory — nothing found to
fix there.

## Architecture

```mermaid
flowchart TB
    subgraph stage2["Stage 2: Parse"]
        parse["dom_parse.c, html_element.c\n(parse.md)"]
    end
    subgraph stage13["Stages 1 / 3: fetch, style, drive the page"]
        pipeline["parser.c\n(pipeline.md)"]
    end
    subgraph stage4["Stage 4: Build layout tree"]
        layouttree["layout_tree.c\n(layout_tree.md)"]
    end
    subgraph stage5["Stage 5: Flow (box model)"]
        box["layout.c -- NaturalSize -> natural_size_t\n(box_layout.md)"]
        inline["inline_layout.c -- Extent -> extent_t\n(inline_layout.md)"]
        flexgrid["flex_layout.c, grid_layout.c -- Track -> track_t\n(flex_grid_layout.md)"]
    end
    subgraph outside["Outside the pipeline"]
        serialize["serialize.c -- the only bool step\n(serialize.md)"]
    end

    parse --> pipeline --> layouttree --> box --> inline --> flexgrid
```

## Consequences

- 91 static functions and 6 file-local types are renamed, each
  confined to its own file — unlike every rename step before this one
  in the series, none of this ripples outside `src/html` itself, since
  none of these identifiers is declared in any header.
- Three new `_t`-suffix collisions, bringing the series' running total
  to five (`Tab`, `DbjConfig`, `Track`, `Extent`, `NaturalSize`).
- The `bool` step is confined entirely to `serialize.c` — every other
  file's `int`-returning helpers already return `bool`.
- The enum step is confined entirely to `dom_parse.c`'s
  `HtmlParseError`.
- `defer` and the `static`+size-expression array-parameter rule are
  both already satisfied throughout; neither gets a step.
- The `layout_node` tagged-union question in `layout_rethink.md` stays
  open — this AADR does not touch it.
- Two `[[nodiscard]]` candidates (`update_media`, `track_length`)
  turned out to have a genuine existing call site that discards the
  result on purpose — caught by the rebuild (`-Wunused-result`) right
  after adding the attribute, not by inspection beforehand. Left
  plain, same as this series has always done when a real ignore site
  exists; recorded here since this is the first AADR where it came up
  twice in one pass.
- Three stray cross-file comments (in `dom_parse.c`, `src/css/style.c`,
  `src/renderer/layout.c`) named a function this pass renamed, ahead
  of or outside its own group's turn — caught by a repo-wide grep
  after each group, same verification step every rename in this
  series has used.

---

(c) 2026 by dbj@dbj.org | MIT license
