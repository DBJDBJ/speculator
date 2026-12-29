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
uid: 2026-12-29-c23-src-css
---

# C23 pass, over src/css

- [C23 pass, over src/css](#c23-pass-over-srccss)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

## Roadmap

Same kind of pass as
[src_html_part.md](src_html_part/src_html_part.md): the identifiers
these files declare for themselves — never reached by `css_part.md`'s
header-only pass over `include/css` — rather than anything that
ripples outward. Unlike `src/html`, this directory needs no folder of
its own: 85 camelCase static functions and one file-local type across
10 files, but zero naming collisions and only one real `bool` step, so
one document covers it, same shape as `browser_part.md`/
`utils_part.md`:

1. Turn the one `int`-returning function that is really a boolean
   into `bool`.
2. Enum underlying types — checked, nothing to do: no file-local enum
   exists anywhere in this directory.
3. Rename every PascalCase/camelCase identifier these files declare to
   `snake_case`, confined to each file, since none of them is declared
   in a header.
4. `[[nodiscard]]` on every query/predicate where ignoring the return
   is always a bug.

Status column uses the shared markup and colours from
[dbj_statuses.md](../../dbj_statuses.md). Every step starts `t.b.d.`;
this table, not the prose above, is the record of progress.

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | step | status | comment |
|---|---|---|---|
| 1 | `bool` flags | <b class="dbj_done"></b> | `color.c`'s `lookup_named_color` converted `int`→`bool`, `0`/`1`→`false`/`true`; it did **not** get `[[nodiscard]]` in step 4 — its one call site, inside `color.c`'s own dispatch function, ignores the return with no check. The other five `static int` functions (`letter_to_int_color` ×2, `declarations.c`'s `read_keyword`/`important_value_end`, `media.c`'s `read_query`) all return a genuine number and stay `int`, as planned |
| 2 | enum underlying type | <b class="dbj_none"></b> | no file-local enum anywhere in `src/css` |
| 3 | snake_case rename | <b class="dbj_done"></b> | 85 functions across 9 files (`font_face.c` already clean) renamed via a word-boundary script, plus `color.c`'s `NamedColor` → `named_color` — no collision confirmed; a repo-wide grep after the rename found zero stray references to any old name |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | added to every query/predicate function confirmed, by call-site grep, to be always consumed; four functions were proactively excluded after that same grep turned up a genuine unconditional ignore-site for each: `declarations.c`'s `read_color` and `apply_box_shorthand`, `grid.c`'s `read_line`, and `values.c`'s `read_unit` (its one bare call site in `css_length_read` uses a pre-set default regardless of success) — checking call sites before marking avoided the add/revert cycle the `src/html` pass needed for `update_media`/`track_length` |

## Decision and reason

Bring `src/css` in line with this repo's
[core coding principles](../../../CLAUDE.md#core-coding-principles),
the same bar `src_html_part.md` just set for its own directory's
file-local helpers: `bool` rather than `int` for flags, `snake_case`
identifiers, `[[nodiscard]]` wherever ignoring a result is always a
bug.

Unlike `src/html`, nothing here forces a naming-collision call —
`NamedColor` case-folds to `named_color`, and nothing in `color.c`
is already named that. This directory's helpers are also already
further along than `src/html`'s were: of the 85 renamed, all but 6
already return `bool` where a flag was called for, so this pass's
`bool` step is one function, not ten.

`defer` is already in use where it is needed (`system_fonts.c`'s four
sites); no other file here holds a resource across more than one exit
path, so there is nothing to add.

## Context

85 camelCase static functions, by file:

```
$ for f in color.c declarations.c font_face.c grid.c media.c parser.c selectors.c style.c system_fonts.c values.c; do
    count=$(grep -oE '^static\s+[A-Za-z_][A-Za-z0-9_ *]*\s+\*?([a-zA-Z_][a-zA-Z0-9_]*)\(' "$f" \
      | sed -E 's/.*[ *]([a-zA-Z_][a-zA-Z0-9_]*)\($/\1/' | grep -cE '^[a-z][a-zA-Z0-9]*[A-Z]')
    echo "$f: $count"
  done
color.c: 4
declarations.c: 19
font_face.c: 0
grid.c: 9
media.c: 6
parser.c: 13
selectors.c: 8
style.c: 9
system_fonts.c: 2
values.c: 15
```

Only one file-local type, no collision:

```
$ grep -n "^typedef\|^} [A-Za-z_]*;" *.c
color.c:9:typedef struct
color.c:13:} NamedColor;
declarations.c:189:typedef struct { const char *name; int value; } css_keyword;
values.c:48:typedef struct expansion
values.c:53:} expansion;
values.c:288:typedef struct calc_term
values.c:296:} calc_term;
```

(`css_keyword`, `expansion`, `calc_term` are already snake_case —
nothing to do there.)

Only one of six `static int`-returning functions is a boolean in
disguise:

```
$ grep -noE '^static\s+int\s+[a-zA-Z_]+\(' *.c
color.c:7:static int letterToIntColor(      -- a hex nibble 0..15
color.c:45:static int lookupNamedColor(     -- 0/1 success/fail: the one bool step
color.c:185:static int letterToIntColor(    -- (forward decl + definition)
declarations.c:206:static int readKeyword(  -- the matched keyword's own value
declarations.c:644:static int importantValueEnd(  -- an index, or -1
media.c:95:static int readQuery(            -- a count of tests parsed
```

Array parameters are already fully compliant with the `static`+
size-expression rule everywhere in this directory — nothing found to
fix there.

## Architecture

```mermaid
flowchart TB
    subgraph current["Current: inherited case style"]
        FILES["color.c, declarations.c, font_face.c, grid.c, media.c,\nparser.c, selectors.c, style.c, system_fonts.c, values.c\ncamelCase statics, one PascalCase type,\none int flag that is really bool"]
    end

    subgraph proposed["Proposed: one style throughout"]
        ALL["every file: snake_case statics and types,\nbool where a flag was called for,\nnodiscard on every query/predicate"]
    end

    FILES -->|steps 1, 3, 4 -- step 2 is none| ALL
```

## Consequences

- All 85 renames are confined to their own files — like
  `src_html_part.md`'s pass, none of this ripples outward, since none
  of these identifiers is declared in a header.
- The `bool` step touches exactly one function; the enum step touches
  none. Both the smallest of any AADR in this series.
- No new `_t`-suffix collision — the series' running total of five
  (`Tab`, `DbjConfig`, `Track`, `Extent`, `NaturalSize`) stays as is.
- `defer` and the `static`+size-expression array-parameter rule are
  both already satisfied throughout; neither gets a step.
- Five `[[nodiscard]]` candidates (`lookup_named_color`, `read_color`,
  `apply_box_shorthand`, `read_line`, `read_unit`) turned out to have
  a genuine ignore call site each; this pass checked call sites before
  marking, so none needed the add/revert cycle `update_media` and
  `track_length` went through in `src_html_part/pipeline.md` and
  `flex_grid_layout.md`.

---

(c) 2026 by dbj@dbj.org | MIT license
