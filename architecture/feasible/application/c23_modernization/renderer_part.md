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
uid: 2026-12-29-c23-renderer-headers
---

# C23 pass, over include/renderer

- [C23 pass, over include/renderer](#c23-pass-over-includerenderer)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

## Roadmap

Five steps. This directory has no `typedef enum` at all, so the shape
differs from [html_part.md](../c23_modernization/html_part.md) and
[css_part.md](../c23_modernization/css_part.md): no enum-underlying-type
step, and the structural discovery here is a different kind of problem
than either of those found, not a `LayoutNode`-style missing union:

1. Normalize every include guard in `include/renderer` to `#pragma once`.
2. Turn the `int` fields and returns that are really booleans into
   `bool`.
3. Structural discovery — see this step's table comment: `ImageElms`
   declares ten fields by hand (`src1`..`src10`, `t1`..`t10`,
   `r1`..`r10`) where an array belongs; not fixed here.
4. Rename every PascalCase/camelCase identifier these headers declare
   to `snake_case`, across `include/renderer` and the files in `src/`
   that reference them.
5. `[[nodiscard]]` on every result/query-returning declaration where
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
| 1 | `#pragma once` everywhere | <b class="dbj_done"></b> | `renderer.h`, `chrome.h`, `suggestions.h` dropped their `#ifndef`/`#define`/`#endif` guards; `make` rebuilds clean |
| 2 | `bool` flags | <b class="dbj_done"></b> | `ImageElms.r1`..`.r10`, `SearchBar.r1`/`.selected`, the globals `SHOW_SETTINGS_MENU`/`SHOW_SEARCH_SUGGESTION`, and `initRenderer`/`verticalScrollbarRect`'s return types are all `bool` now; every `0`/`1` literal assignment, comparison (`searchBar.r1 == 1`) and designated initializer at every call site in `address_bar.c`, `settings.c`, `tab_bar.c`, `events.c`, `renderer.c`, `layout.c` updated to `false`/`true` to match; `make` rebuilds clean |
| 3 | `ImageElms`: ten fields, not an array | <b class="dbj_none"></b> | `ImageElms` (`renderer.h`) declares `src1`..`src10`, `t1`..`t10`, `r1`..`r10` by hand instead of three `[10]` arrays; `initElementTextures` (`src/renderer/renderer.c`) already builds a local `{src_i, &t_i}` array just to loop over them once, at init — proof the shape is known to be an array, just not declared as one. Not fixed here: turning it into a real array would touch roughly five files and dozens of individual `.t3`/`.r7`-style accesses in `address_bar.c`, `settings.c`, `tab_bar.c`, `events.c`, each naming one specific icon by position, not iterating — a bigger, riskier change than this pass's scope. Unlike `html_part.md`'s step 4 or `css_part.md`'s step 4, this is not a tagged-union check — there is no `kind` field here and no variant data, just hand-unrolled parallel arrays — so `none` here means a different kind of discovery, flagged the same way: found, not fixed, not forgotten |
| 4 | snake_case rename | <b class="dbj_done"></b> | types: `ImageElms`→`image_elms`, `SearchBar`→`search_bar_state`; functions: `initRenderer`, `shutdownRenderer`, `updateWindowSize`, `drawBorder`, `drawSearchBar`, `drawStatusBar`, `setStatusMessage`, `renderPage`, `verticalScrollbarRect`, `drawVerticalScrollbar`, `renderSetting`, `settingsRowHeight`, `settingsMenuRect`, `addressBarRect`, `addressTextStartX`, `addressCursorFromX`, `suggestionAt`, `suggestionCount`, `suggestionTextAt`, `initImageElms`, `initTextElms`, `findSuggestions`; globals: `borderIcons`→`border_icons`, `searchIcons`→`search_icons`, `searchBar`→`search_bar`; via word-boundary replace across `include/renderer`, `include/utils/dbj_config.h` (one prose comment naming `drawStatusBar()`) and 14 files in `src/`. The global `SearchBar searchBar;` was the one naming collision this directory has that `html_part.md`/`css_part.md` did not — resolved as planned: type `search_bar_state`, variable `search_bar`. `WINDOW_W`, `BORDER_HEIGHT`, `SHOW_SETTINGS_MENU` and the rest of the `SCREAMING_SNAKE` globals stayed as they are; `make` rebuilds with zero warnings, binary launches without crashing |
| 5 | C23 attributes | <b class="dbj_done"></b> | `[[nodiscard]]` added to `init_renderer`, `vertical_scrollbar_rect`, `settings_row_height`, `settings_menu_rect`, `address_bar_rect`, `address_text_start_x`, `address_cursor_from_x`, `suggestion_at`, `suggestion_count`, `suggestion_text_at` (`renderer.h`) and `find_suggestions` (`suggestions.h`); `[[unsequenced]]`/`[[reproducible]]` not retried — `html_part.md` step 6 already confirmed gcc-15 rejects both wherever placed; `make` rebuilds with zero warnings |

## Decision and reason

Bring `include/renderer` in line with this repo's
[core coding principles](../../../../CLAUDE.md#core-coding-principles),
the same bar [html_part.md](../c23_modernization/html_part.md) and
[css_part.md](../c23_modernization/css_part.md) set for `include/html`
and `include/css`: `#pragma once` throughout, `bool` rather than `int`
for flags, and `snake_case` identifiers — never `PascalCase` or
`camelCase`.

This directory is smaller and plainer than either of those two: three
headers, 150 lines, no enum at all, and (confirmed by grep) no
`DBJ_MAKERESULT_DECL` use either — nothing here returns a tagged-union
result, so there is no missing-alias step like `css_part.md`'s step 3.
What it does carry, that the other two did not, is one unavoidable
naming collision (`SearchBar`/`searchBar`) and one structural
discovery that is not a tagged-union gap but still worth refusing to
paper over.

## Context

All three headers still guard with `#ifndef`/`#define`, not `#pragma
once`:

```
$ grep -n "#ifndef\|#pragma once" include/renderer/*.h
include/renderer/chrome.h:1:#ifndef RENDERER_CHROME_H
include/renderer/renderer.h:1:#ifndef RENDERER_H
include/renderer/suggestions.h:1:#ifndef RENDERER_SUGGESTIONS_H
```

`ImageElms`'s own init code already treats its ten numbered fields as
an array internally:

```
src/renderer/renderer.c:142:        {elements->src1, &elements->t1}, {elements->src2, &elements->t2},
src/renderer/renderer.c:146:        {elements->src9, &elements->t9}, {elements->src10, &elements->t10}
```

The rename in step 4 is the one step that reaches outside this
directory, same structural reason as the other two AADRs in this
series: 15 files in `src/renderer`, `src/browser` and `src/main.c`
reference these types, functions and globals.

## Architecture

```mermaid
flowchart TB
    subgraph current["Current: inherited guard and case style"]
        HDRS["renderer.h / chrome.h / suggestions.h\nifndef guards, PascalCase/camelCase,\nint flags that are really bool"]
    end

    subgraph proposed["Proposed: one style throughout"]
        ALL["every header: pragma once,\nsnake_case types, functions, globals,\nbool flags"]
    end

    ARRAY["image_elms: stays ten hand-declared fields --\nstep 3 found the array shape, didn't force it"]

    HDRS -->|steps 1, 2, 4, 5| ALL
```

## Consequences

- Step 4 touches 15 files outside `include/renderer` — smaller than
  `html_part.md`'s 15 and `css_part.md`'s 29, since this directory's
  types reach only the chrome/UI code, not the page-rendering pipeline.
- Step 3 closes as `none`: `ImageElms` stays ten hand-declared fields,
  not an array. The fix is known (the code already builds the array
  shape once, internally, to iterate) but applying it means touching
  every one of the ~30 individual `.src3`/`.t7`/`.r2`-style call sites
  across five files, each naming a specific icon by position — a
  separate, larger decision, not assumed by this AADR.
- `SearchBar`/`searchBar` is the one case in this series where plain
  case-folding does not work: the type becomes `search_bar_state`, the
  variable `search_bar`, rather than both becoming the same word.
- `SCREAMING_SNAKE` globals and macros are explicitly out of scope for
  the rename (step 4), same as `html_part.md` and `css_part.md`.
- `defer` is out of scope entirely: these are header declarations; the
  function bodies that would use `defer` live in `src/renderer/*.c`,
  covered by a later AADR once this one lands.

---

(c) 2026 by dbj@dbj.org | MIT license
