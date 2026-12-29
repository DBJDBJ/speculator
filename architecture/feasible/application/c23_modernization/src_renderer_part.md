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
uid: 2026-12-29-c23-src-renderer
---

# C23 pass, over src/renderer

- [C23 pass, over src/renderer](#c23-pass-over-srcrenderer)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

## Roadmap

Last directory in the `src/` phase: the identifiers these eight files
declare for themselves, never reached by `renderer_part.md`'s
header-only pass over `include/renderer`. One document, same shape as
[src_css_part.md](src_css_part.md) and
[src_network_part.md](src_network_part.md): 21 camelCase static
functions across 6 files (`settings.c`, `suggestions.c` already
clean), zero file-local types, zero naming collisions -- the smallest
decision load of any `src/` AADR so far.

1. Turn the `int` flags that are really booleans into `bool`:
   `page.c`'s `cursorIsHand` and `setLinkCursor`'s `hovering`
   parameter, `status_bar.c`'s `lowHeadroom`.
2. Enum underlying type -- checked, nothing to do: no file-local enum
   exists anywhere in this directory.
3. Rename every camelCase identifier these files declare to
   `snake_case`, confined to each file, since none of them is
   declared in a header.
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
| 1 | `bool` flags | <b class="dbj_done"></b> | `page.c`'s file-scope static `cursorIsHand` and `setLinkCursor`'s `hovering` parameter, `status_bar.c`'s local `lowHeadroom`, all converted to `bool`; `make` rebuilds clean |
| 2 | enum underlying type | <b class="dbj_none"></b> | no file-local enum anywhere in `src/renderer` |
| 3 | snake_case rename | <b class="dbj_done"></b> | 21 functions across 6 files (`settings.c`, `suggestions.c` already clean) renamed via a word-boundary script; no naming collision, as expected -- repo-wide grep after the rename found zero stray references |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | added to 8 query/predicate functions (`visible_suggestions`, `address_text_width_to`, `link_around`, `opacity_of`, `is_mouse_in`, `underline_around`, `draw_svg`, `child_of_kind`), all confirmed by call-site grep to be always consumed; zero false positives on rebuild |

## Decision and reason

Bring `src/renderer` in line with this repo's
[core coding principles](../../../CLAUDE.md#core-coding-principles),
closing out the `src/` phase this series has worked through
directory by directory: `bool` rather than `int` for flags,
`snake_case` identifiers, `[[nodiscard]]` wherever ignoring a result
is always a bug.

Unlike `src/html` and `src/browser`, nothing here forces a
naming-collision call -- this directory declares no file-local type
at all, so step 3 is a pure mechanical rename with no `_t`-suffix
decision to make, the lightest step 3 of any AADR in this series.

## Context

21 camelCase static functions, by file:

```
$ for f in address_bar.c layout.c page.c renderer.c settings.c status_bar.c suggestions.c tab_bar.c; do
    count=$(grep -oE '^static\s+[A-Za-z_][A-Za-z0-9_ *]*\s+\*?([a-zA-Z_][a-zA-Z0-9_]*)\(' "$f" \
      | sed -E 's/.*[ *]([a-zA-Z_][a-zA-Z0-9_]*)\($/\1/' | sort -u | grep -cE '^[a-z][a-zA-Z0-9]*[A-Z]')
    echo "$f: $count"
  done
address_bar.c: 3
layout.c: 14
page.c: 1
renderer.c: 1
settings.c: 0
status_bar.c: 1
suggestions.c: 0
tab_bar.c: 1
```

No file-local type anywhere in this directory:

```
$ grep -n "^typedef\|^} [A-Za-z_]*;" src/renderer/*.c
(no output)
```

Two more `int` flags in disguise, found reading past the function
signatures step 1's own grep only catches:

```
$ grep -n "static int cursorIsHand\|int lowHeadroom" src/renderer/page.c src/renderer/status_bar.c
page.c:8:static int cursorIsHand = 0;
status_bar.c:78:    int lowHeadroom = (capacityMb - usedMb) < 1.0;
```

`cursorIsHand` is compared against and assigned from
`setLinkCursor`'s `hovering` parameter (itself called with
`tab->hoveredLink || tab->hoveredDetails`, a boolean expression), and
`lowHeadroom` is a `< 1.0` comparison result used only in a ternary --
both genuine booleans, not counts or coordinates like the rest of
this directory's `int` locals.

No `DBJ_MAKERESULT_DECL` use anywhere in `src/renderer` -- the
macro-seam gotcha `network_part.md` hit does not apply here.

## Architecture

```mermaid
flowchart TB
    subgraph current["Current: inherited case style"]
        FILES["address_bar.c, layout.c, page.c, renderer.c,\nstatus_bar.c, tab_bar.c\ncamelCase statics, three bool-in-disguise int spots"]
    end

    subgraph proposed["Proposed: one style throughout"]
        ALL["every file: snake_case statics,\nbool where a flag was called for,\nnodiscard on every query/predicate"]
    end

    FILES -->|steps 1, 3, 4 -- step 2 is none| ALL
```

## Consequences

- All 21 renames are confined to their own files -- like every other
  AADR in this series, none of these identifiers is declared in a
  header, so nothing ripples outward.
- No new `_t`-suffix collision -- the series' running total stays
  unchanged by this AADR, the first `src/` directory not to add one.
- This closes out the `src/` phase: every directory under `src/`
  (`html`, `css`, `network`, `browser`, `renderer`) and `main.c` now
  has its own AADR in this series.
- `defer` is out of scope: nothing in this directory holds a resource
  across more than one exit path.

---

(c) 2026 by dbj@dbj.org | MIT license
