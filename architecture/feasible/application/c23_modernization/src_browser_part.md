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
uid: 2026-12-29-c23-src-browser
---

# C23 pass, over src/browser

- [C23 pass, over src/browser](#c23-pass-over-srcbrowser)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

## Roadmap

Same kind of pass as [src_html_part.md](src_html_part/src_html_part.md)
and [src_css_part.md](src_css_part.md): the identifiers these five
files declare for themselves, never reached by `browser_part.md`'s
header-only pass over `include/browser`. One document covers it,
same shape as `src_css_part.md`: 51 camelCase static functions, 4
file-local types and 6 file-scope statics across 5 files, two of
which force the same `_t`-suffix naming-collision call the series has
already made five times.

1. Turn the `int` locals and globals that are really booleans into
   `bool`; leave the three `SDL_CreateThread` entry points' `int`
   returns alone -- that signature is SDL's, not this codebase's.
2. Give `ContextMenuKind` and `ContextMenuAction` (`events.c`) an
   explicit underlying type.
3. Rename every PascalCase/camelCase identifier these files declare
   to `snake_case`, confined to each file, since none of them is
   declared in a header. `ContextMenuKind` and `Picture` are this
   step's two naming collisions.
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
| 1 | `bool` flags | <b class="dbj_done"></b> | `events.c`'s `draggingScrollbar` (file-scope static) and the local `taken` in `mouse_down`'s suggestion-click branch converted to `bool`; `tabs.c`'s two `taken` locals (`pushHistory`, `navigate_tab`) and one `ok` local (`start_tab_load`) converted too; `loadFontFaces`/`loadPictures`/`loadTab` stayed `int` as planned -- all three are `SDL_CreateThread` entry points; `make` rebuilds clean |
| 2 | enum underlying type | <b class="dbj_done"></b> | `ContextMenuKind`/`ContextMenuAction` (`events.c`) got `: unsigned char`; `make` rebuilds clean |
| 3 | snake_case rename | <b class="dbj_done"></b> | 51 functions across 5 files, plus 6 file-scope statics (`addressUndoText`, `lastSyncedTab`, `lastSyncedSrc`, `cancelledFontFaces`, `cancelledPictures`, `cancelledLoads`) and the `contextMenu*` globals renamed via a word-boundary script; `ContextMenuKind`→`context_menu_kind_t` (collides with the file-scope static `contextMenuKind`) and `Picture`→`picture_t` (collides with a local named `picture` in `pictures.c`) applied by hand after the script ran; `ContextMenuAction`→`context_menu_action` and `FontFaceFetch`→`font_face_fetch` had no collision -- `ContextMenuAction` was initially left out of the script's rename map by mistake and caught by the repo-wide grep sweep, same safety net that caught three stray cross-file comments (`src/renderer/address_bar.c`'s `mouseDown`, `include/renderer/renderer.h`'s `loadTab` and `mouseDown`, both fixed to `load_tab`/`mouse_down`) |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | added to 19 query/predicate functions across all 5 files, each confirmed by call-site grep to be always consumed before marking; zero false positives on rebuild, unlike the `src/html` pass |

## Decision and reason

Bring `src/browser` in line with this repo's
[core coding principles](../../../CLAUDE.md#core-coding-principles),
the same bar `src_html_part.md` and `src_css_part.md` already set for
their own directories' file-local helpers: `bool` rather than `int`
for flags, `snake_case` identifiers, `[[nodiscard]]` wherever
ignoring a result is always a bug.

This directory sits between the two in how much it forces: like
`src/html`, it has naming collisions (`ContextMenuKind`, `Picture`)
and `SDL_CreateThread` entry points whose `int` return is not this
codebase's to change, the same external-API constraint `src_network_part.md`
found for libcurl's callbacks; like `src/css`, there is no need for
its own folder -- five files, one document.

## Context

51 camelCase static functions, by file:

```
$ for f in address_resolve.c events.c font_faces.c pictures.c tabs.c; do
    count=$(grep -oE '^static\s+[A-Za-z_][A-Za-z0-9_ *]*\s+\*?([a-zA-Z_][a-zA-Z0-9_]*)\(' "$f" \
      | sed -E 's/.*[ *]([a-zA-Z_][a-zA-Z0-9_]*)\($/\1/' | sort -u | grep -cE '^[a-z][a-zA-Z0-9]*[A-Z]')
    echo "$f: $count"
  done
address_resolve.c: 3
events.c: 26
font_faces.c: 8
pictures.c: 5
tabs.c: 9
```

Four file-local types, two collisions:

```
$ grep -n "^typedef\|^} [A-Za-z_]*;" src/browser/*.c
events.c:519:typedef enum
events.c:524:} ContextMenuKind;
events.c:526:typedef enum
events.c:538:} ContextMenuAction;
font_faces.c:22:typedef struct
font_faces.c:28:} FontFaceFetch;
pictures.c:18:typedef struct
pictures.c:23:} Picture;
```

`ContextMenuKind` case-folds to `context_menu_kind`, already in use
as a file-scope static variable:

```
$ grep -n "ContextMenuKind\|contextMenuKind" src/browser/events.c
524:} ContextMenuKind;
544:static ContextMenuKind contextMenuKind = CONTEXT_MENU_NONE;
```

`Picture` case-folds to `picture`, already in use as a local in the
function that walks the load's own array of them:

```
$ grep -n "\bPicture\b\|\bpicture\b" src/browser/pictures.c
18:typedef struct
23:} Picture;
35:    Picture pictures[];
...
148:            const Picture *picture = &load->pictures[load->placed];
149:            html_element *html = &picture->tag->element.html;
```

Both get the same `_t`-suffix treatment this series has already used
for `Tab`, `DbjConfig`, `Track`, `Extent`, `NaturalSize` and
`Response`: `ContextMenuKind`→`context_menu_kind_t`,
`Picture`→`picture_t`. `ContextMenuAction` and `FontFaceFetch` have no
colliding identifier in their files and rename without ceremony.

Three of the 51 functions are `SDL_CreateThread` entry points, kept
`int` by SDL's own `int (*)(void*)` signature, the same category of
exception `src_network_part.md` made for libcurl's callbacks:

```
$ grep -n "SDL_CreateThread" src/browser/*.c
font_faces.c:207:    load->thread = SDL_CreateThread(loadFontFaces, "font faces", load);
pictures.c:127:    load->thread = SDL_CreateThread(loadPictures, "pictures", load);
tabs.c:320:    load->thread = SDL_CreateThread(loadTab, "page loader", load);
```

No `DBJ_MAKERESULT_DECL` use anywhere in `src/browser` -- the
macro-seam gotcha `network_part.md` hit does not apply here.

## Architecture

```mermaid
flowchart TB
    subgraph current["Current: inherited case style"]
        FILES["address_resolve.c, events.c, font_faces.c,\npictures.c, tabs.c\ncamelCase statics, 4 PascalCase types,\nfive bool-in-disguise int spots"]
    end

    subgraph proposed["Proposed: one style throughout"]
        ALL["every file: snake_case statics and types,\nbool where a flag was called for,\nnodiscard on every query/predicate"]
    end

    FILES -->|steps 1, 2, 3, 4| ALL
```

## Consequences

- All 51 renames are confined to their own files -- like every other
  AADR in this series, none of these identifiers is declared in a
  header, so nothing ripples outward.
- Two new `_t`-suffix collisions (`ContextMenuKind`, `Picture`),
  bringing the series' running total to eight (`Tab`, `DbjConfig`,
  `Track`, `Extent`, `NaturalSize`, `Response`, `ContextMenuKind`,
  `Picture`).
- `loadFontFaces`/`loadPictures`/`loadTab` keep their `int` return
  regardless of step 1, since all three are `SDL_CreateThread` entry
  points, not this codebase's choice.
- `defer` is already in use throughout (`tabs.c`'s `start_tab_load`,
  `push_history`, `navigate_tab`); nothing more to add.

---

(c) 2026 by dbj@dbj.org | MIT license
