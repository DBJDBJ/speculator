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
uid: 2026-12-29-c23-css-headers
---

# C23 pass, over include/css

- [C23 pass, over include/css](#c23-pass-over-includecss)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

## Roadmap

Six steps, same order and reasoning as
[html_part.md](../c23_modernization/html_part.md)'s: smallest and most
contained first, the cross-cutting rename second-to-last, attributes
last since they apply to the renamed declarations:

1. Normalize every include guard in `include/css` to `#pragma once`.
2. Give every enum without one an explicit underlying type, and turn
   the `int` fields that are really booleans (`Styles.fitContent`,
   `Styles.flexDirection`, `Styles.flexWrap`, `cssLengthIsAuto`'s
   return) into `bool`.
3. Add the missing snake_case result alias for `CssRulesResult`
   (`selectors.h`), matching the `dom_result`/`html_element_result`
   precedent `html_part.md` step 3 established.
4. Tagged-union check — see this step's table comment: unlike
   `LayoutNode`, nothing here needs one; everything that should be a
   tagged union already is.
5. Rename every PascalCase/camelCase identifier these headers declare
   to `snake_case`, across `include/css` and the files in `src/` and
   `include/` that reference them.
6. `[[nodiscard]]` on every result/query-returning declaration where
   ignoring the return is always a bug.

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
| 1 | `#pragma once` everywhere | <b class="dbj_done"></b> | all 8 headers dropped their `#ifndef`/`#define`/`#endif` guards for `#pragma once`; `system_fonts.h`'s oddly-spelled `SYSTEM_FONTS_H` guard went with it, no separate fix needed; `make` rebuilds clean |
| 2 | enum underlying type + `bool` flags | <b class="dbj_done"></b> | `DisplayOuter`, `DisplayInner`, `CSSUnit`, `JustifyContent`, `AlignItems`, `GridAxis`, `GridLineKind`, `Position`, `FontFamilyTag`, `BoxSide` (`parser.h`) and `TrackSizeKind`, `ContentSize` (`grid.h`) all got `: unsigned char`; `Styles.fitContent`, `Styles.flexDirection`, `Styles.flexWrap` are now `bool` (every call site already only ever wrote 0/1); `cssLengthIsAuto` now returns `bool`; `make` rebuilds clean, a standalone `gcc-15 -std=c23 -Wswitch-enum -Werror -fsyntax-only` pass over every file with a switch on one of these enums (`style.c`, `values.c`, `declarations.c`, `grid.c`, `flex_layout.c`, `layout.c`, `grid_layout.c`, `renderer/layout.c`) found nothing unhandled |
| 3 | `css_rules_result` alias | <b class="dbj_done"></b> | `typedef CssRulesResult css_rules_result;` added next to `DBJ_MAKERESULT_DECL(CssRules, css_rule_list)`, matching `dom_result`/`html_element_result`; `css_rules_parse`'s declaration and definition (`src/css/parser.c`) and its one call site (`src/html/parser.c`) now use `css_rules_result` |
| 4 | tagged-union check: nothing needed | <b class="dbj_none"></b> | looked for a `LayoutNode`-shaped gap — a flat struct with a kind tag but no real `union` — and found none: `track_size` (`grid.h`) is already a tagged union keyed by `track_size_kind`; `css_font_family` (`parser.h`) already keyed by `css_font_family_tag`; `css_part` and `css_media_test` (`selectors.h`, `media.h`) already keyed by their own kind fields. `css_styles` itself is the one large flat struct here, but it is not a union candidate: a computed style is not tagged variant data, it is one flat property bag by definition — there is no "kind" to switch on. `none` here means confirmed-not-needed, not deferred — contrast with [layout_rethink.md](../../logic/layout-rethink/layout_rethink.md), where the same check on `LayoutNode` found a real gap that two design attempts then failed to close safely |
| 5 | snake_case rename | <b class="dbj_done"></b> | every PascalCase type (`CSSLength`→`css_length`, `Styles`→`css_styles`, `Border`→`css_border`, `FontFamily`→`css_font_family`, `FontFamilyTag`→`css_font_family_tag`, `FontCache`→`css_font_cache`, `SystemFontMatch`→`css_system_font_match`, `ContentNode`→`css_content_node`, `StyleNode`→`css_style_node`, `DisplayOuter`→`display_outer`, `DisplayInner`→`display_inner`, `CSSUnit`→`css_unit`, `JustifyContent`→`justify_content`, `AlignItems`→`align_items`, `GridAxis`→`grid_axis`, `GridLineKind`→`grid_line_kind`, `GridLine`→`grid_line`, `GridLines`→`grid_lines`, `Position`→`css_position`, `BoxSide`→`box_side`, `TrackSizeKind`→`track_size_kind`, `ContentSize`→`content_size`, `TrackSize`→`track_size`, `GridTrack`→`grid_track`, `GridTrackList`→`grid_track_list`) and camelCase function (`makeCSSLength`, `cssLengthIsAuto`, `cssLengthToPixels`, `parseCSS`, `parseStyle`, `parseInt`, `parseColor`, `parseRGB`, `parseCSSProperties`, `logSystemFontProbe`, `systemFontMatch`, `systemGenericFontPath`) renamed to `snake_case`, via word-boundary replace across `include/css` and 29 files in `src/`/`include/` that reference them (6 more than this document's original 23-file estimate, which only counted a subset of the identifiers); `Position` and `Styles` deliberately renamed to `css_position`/`css_styles`, not the bare word, since both collide with common local-variable names across `src/css` and `src/html`; two deliberate exceptions left un-renamed, both prose using "Styles" as a verb or sentence-starting word, not the type: `src/html/layout_tree.c`'s "Styles stay:" and `include/html/parser.h`'s "Styles and lays out tab's whole page again"; `make` rebuilds with zero warnings, binary launches without crashing |
| 6 | C23 attributes | <b class="dbj_done"></b> | `[[nodiscard]]` added to every declaration whose return must not be silently dropped: `css_rules_parse`/`css_rules_match` (`selectors.h`), `css_grid_apply`/`css_grid_tracks` (`grid.h`), `css_value_expand`/`css_custom_property_set`/`css_length_read`/`css_content_read`/`css_value_part_end` (`values.h`), `css_inherited_style` (`style.h`), `system_font_match`/`system_generic_font_path` (`system_fonts.h`), and `parser.h`'s `static inline` helpers `make_css_length`/`css_length_is_auto`/`css_length_to_pixels`; `[[unsequenced]]`/`[[reproducible]]` not retried — `html_part.md` step 6 already confirmed gcc-15 rejects both wherever placed; `make` rebuilds with zero warnings |

## Decision and reason

Bring `include/css` in line with this repo's
[core coding principles](../../../../CLAUDE.md#core-coding-principles),
the same bar [html_part.md](../c23_modernization/html_part.md) set for
`include/html`: `#pragma once` throughout, explicit enum underlying
types, `bool` rather than `int` for flags, and `snake_case`
identifiers — never `PascalCase` or `camelCase`.

`media.h`, `font_face.h`, `selectors.h` and `values.h` already meet
most of this bar — `snake_case`, `enum : unsigned char`, `constexpr`,
the `static`-array-parameter form, and `selectors.h` even has the
tagged-union result pattern in place, just missing its snake_case
alias. `parser.h` and `grid.h` predate that and still carry the
inherited capitalized style this decision retires, same relationship
`dom_node.h` had to the rest of `include/html`.

## Context

Every header in the directory still guards with `#ifndef`/`#define`,
not `#pragma once`:

```
$ grep -n "#ifndef\|#pragma once" include/css/*.h
include/css/font_face.h:1:#ifndef CSS_FONT_FACE_H
include/css/grid.h:1:#ifndef CSS_GRID_H
include/css/media.h:1:#ifndef CSS_MEDIA_H
include/css/parser.h:1:#ifndef CSS_PARSER_H
include/css/selectors.h:1:#ifndef CSS_SELECTORS_H
include/css/style.h:1:#ifndef CSS_STYLE_H
include/css/system_fonts.h:1:#ifndef SYSTEM_FONTS_H
include/css/values.h:1:#ifndef CSS_VALUES_H
```

`parser.h` carries ten plain `typedef enum { ... }` declarations with
no underlying type, `grid.h` two more — the rest of the directory
already uses `enum : unsigned char` throughout:

```
$ grep -n "typedef enum" include/css/parser.h include/css/grid.h | wc -l
12
```

The rename in step 5 is the one step that reaches outside this
directory, same structural reason as `html_part.md`'s step 5: a
`Styles` value sits on every styled `dom_node`, so every file that
walks or paints the layout tree touches these types too.

## Architecture

```mermaid
flowchart TB
    subgraph current["Current: mixed guard and case style"]
        CLEAN["media.h / font_face.h /\nselectors.h / values.h\npragma-once-ready: snake_case,\nenum : unsigned char already"]
        DIRTY["parser.h / grid.h /\nstyle.h / system_fonts.h\nifndef guards, PascalCase/camelCase,\nenums with no underlying type"]
    end

    subgraph proposed["Proposed: one style throughout"]
        ALL["every header: pragma once,\nsnake_case types and functions,\nevery enum : unsigned char"]
    end

    UNION["Styles: stays one flat property bag --\nnot tagged variant data, no kind to switch on"]

    DIRTY -->|steps 1, 2, 5| ALL
    CLEAN -->|steps 1, 3 only| ALL
```

## Consequences

- Step 5 touches 23 files outside `include/css` — more than
  `html_part.md`'s 15, since `Styles` reaches every styled element,
  not just the ones a handful of files special-case.
- Step 4 closes as `none`, meaning confirmed-not-needed rather than
  deferred: this directory already applies the tagged-union pattern
  everywhere it fits (`TrackSize`, `FontFamily`, `css_part`,
  `css_media_test`); the one large flat struct, `Styles`, is not a
  union candidate because it carries no variant tag to key on.
  `layout_rethink.md` is where the real, still-open gap lives.
- `Position` and `Styles` rename to `css_position`/`css_styles`, not
  the bare word, since both are common local-variable names across
  `src/css` and `src/html` — a bare-word type would collide with that
  usage at the point of declaration.
- No `default` case is added to any new switch on a CSS enum, per this
  repo's core coding principles — a variant nothing handles is a build
  break (`-Wswitch-enum`), not a silent fallthrough.
- `SCREAMING_SNAKE` enum constants and macros are explicitly out of
  scope for the rename (step 5), same as `html_part.md`.
- `defer` is out of scope entirely: these are header declarations: the
  function bodies that would use `defer` live in `src/css/*.c`,
  covered by a later AADR once this one lands.

---

(c) 2026 by dbj@dbj.org | MIT license
