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
uid: 2026-12-29-c23-browser-headers
---

# C23 pass, over include/browser

- [C23 pass, over include/browser](#c23-pass-over-includebrowser)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

## Roadmap

Four steps, same shape as
[renderer_part.md](../c23_modernization/renderer_part.md): one enum,
no `DBJ_MAKERESULT_DECL` use, no tagged-union-shaped discovery (`Tab`
is a flat per-tab state bag, same category as `css_styles` — not
variant data):

1. Normalize every include guard in `include/browser` to `#pragma once`.
2. Turn the `int` fields and parameters that are really booleans into
   `bool`.
3. Rename every PascalCase/camelCase identifier these headers declare
   to `snake_case`, across `include/browser` and the files in `src/`
   that reference them — including `Tab` itself, this directory's one
   unavoidable naming collision (see this step's table comment).
4. `[[nodiscard]]` on every result/query-returning declaration where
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
| 1 | `#pragma once` everywhere | <b class="dbj_done"></b> | `tabs.h`, `events.h`, `font_faces.h`, `pictures.h`, `address_resolve.h` dropped their `#ifndef`/`#define`/`#endif` guards; `make` rebuilds clean |
| 2 | `bool` flags | <b class="dbj_done"></b> | `Tab.bookmarked` and `events.h`'s `handleEvent(SDL_Event event, int *running)` are `bool` now; `running` threaded as `bool *` from `main.c` through the public `handle_event` into the static helpers `keyDown`/`mouseDown`/`handleSettingsMenuClick` in `events.c` (`handleSettingsMenuClick`'s own `int` return converted to `bool` too, since it's a plain success/fail disguised as `int`, same as `initRenderer`/`verticalScrollbarRect` were in `renderer_part.md`); every `0`/`1` literal assignment updated to `false`/`true` to match. `TAB_STATE` got `: unsigned char`; `make` rebuilds clean |
| 3 | snake_case rename | <b class="dbj_done"></b> | functions: `addTab`, `closeTab`, `clearTabs`, `updateTabLoads`, `startTabLoad`, `navigateTab`, `goBackTab`, `goForwardTab`, `reloadTab`, `maxTabOffset`, `tabWidth`, `resolveAddressBarInput`, `handleEvent`, `syncAddressBarText`, `drawContextMenu`, `startFontFaces`, `updateFontFaces`, `cancelFontFaces`, `collectCancelledFontFaces`, `startPictures`, `updatePictures`, `cancelPictures`, `collectCancelledPictures`; globals: `tabHead`→`tab_head`, `tabTail`→`tab_tail`, `currentTab`→`current_tab`, `hoveredCloseTab`→`hovered_close_tab`, `tabOffset`→`tab_offset`; opaque forward-declared types `TabLoad`, `PictureLoad`, `FontFaceLoad` → `tab_load`, `picture_load`, `font_face_load`. `Tab`→`tab_t`, `TAB_STATE`→`tab_state_t`, DBJ's explicit choice of the POSIX `_t` suffix over a descriptive qualifier or a bare case-fold. Struct field names inside `Tab` stayed as-is. Word-boundary replace caught one real false positive the other three AADRs in this series didn't hit: the UI label string literal `"New Tab"` (`settings.c`, two sites in `events.c`) became `"New tab_t"` and was reverted back by hand — a prose-style exception, same category as `html_part.md`'s `"<Text: %.*s>"` and `css_part.md`'s two "Styles"-as-prose sentences, just inside a string literal rather than a comment this time. 26 files repo-wide reference these identifiers (1 fewer than this document's 27-file estimate); `make` rebuilds with zero warnings, binary launches without crashing |
| 4 | C23 attributes | <b class="dbj_done"></b> | `[[nodiscard]]` added to `max_tab_offset`, `tab_width` (`tabs.h`) and `resolve_address_bar_input` (`address_resolve.h`); `[[unsequenced]]`/`[[reproducible]]` not retried — `html_part.md` step 6 already confirmed gcc-15 rejects both wherever placed; `make` rebuilds with zero warnings |

## Decision and reason

Bring `include/browser` in line with this repo's
[core coding principles](../../../../CLAUDE.md#core-coding-principles),
the same bar the other three AADRs in this series set:
`#pragma once` throughout, `bool` rather than `int` for flags, and
`snake_case` identifiers — never `PascalCase` or `camelCase`.

Unlike `html_part.md`, `css_part.md` and `renderer_part.md`, this
directory forces one genuinely hard naming call rather than a
contained one: `Tab` is not a local struct used by a handful of files,
it is the central per-tab state every stage of
[the_pipeline.md](../../logic/the_pipeline/the_pipeline.md) reads or
writes. DBJ's choice — the `_t` suffix (`tab_t`, `tab_state_t`) rather
than a descriptive qualifier (`browser_tab`) or a bare case-fold
(`tab`) — is recorded here as the decision, and in
[layout_rethink.md](../../logic/layout-rethink/layout_rethink.md) as
the reasoning that led to it, since `Tab` is also what
`layout_node`'s own lifecycle (`LAYOUT`, `layoutAllocations`) is
anchored to.

## Context

All five headers still guard with `#ifndef`/`#define`, not `#pragma
once`:

```
$ grep -n "#ifndef\|#pragma once" include/browser/*.h
include/browser/address_resolve.h:1:#ifndef BROWSER_ADDRESS_RESOLVE_H
include/browser/events.h:1:#ifndef BROWSER_EVENTS_H
include/browser/font_faces.h:1:#ifndef BROWSER_FONT_FACES_H
include/browser/pictures.h:1:#ifndef BROWSER_PICTURES_H
include/browser/tabs.h:1:#ifndef BROWSER_TABS_H
```

The rename in step 3 is the one step that reaches outside this
directory, same structural reason as every other AADR in this series:
27 files in `src/browser`, `src/html`, `src/css`, `src/renderer` and
`src/main.c` reference `Tab` and its siblings.

## Architecture

```mermaid
flowchart TB
    subgraph current["Current: inherited guard and case style"]
        HDRS["tabs.h / events.h / font_faces.h /\npictures.h / address_resolve.h\nifndef guards, PascalCase/camelCase,\nint flags that are really bool"]
    end

    subgraph proposed["Proposed: one style throughout"]
        ALL["every header: pragma once,\nsnake_case types, functions, globals,\nbool flags"]
    end

    TABT["Tab -> tab_t, TAB_STATE -> tab_state_t --\nthe _t suffix, DBJ's choice, not a bare\ncase-fold or a descriptive qualifier"]

    HDRS -->|steps 1, 2, 3, 4| ALL
```

## Consequences

- Step 3 touches 27 files outside `include/browser` — the largest
  ripple among the three smaller AADRs in this series
  (`renderer_part.md`'s was 15), since `Tab` reaches every directory
  that touches a page: `html/`, `css/`, `renderer/`, `browser/` itself.
- `Tab`/`TAB_STATE` become `tab_t`/`tab_state_t`, DBJ's explicit
  choice of the POSIX `_t` suffix convention, recorded here and in
  [layout_rethink.md](../../logic/layout-rethink/layout_rethink.md).
- Struct field names inside `Tab` stay as-is — only types, functions
  and globals are in scope for the rename, same restriction every
  AADR in this series has kept.
- `SCREAMING_SNAKE` enum constants (`TAB_UNINITIALIZED`, `TAB_LOADING`,
  `TAB_READY`) stay untouched, out of scope same as every other AADR
  here.
- `defer` is out of scope entirely: these are header declarations; the
  function bodies that would use `defer` live in `src/browser/*.c`,
  covered by a later AADR once this one lands.

---

(c) 2026 by dbj@dbj.org | MIT license
