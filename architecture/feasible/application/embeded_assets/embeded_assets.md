---
version: 0.3
author: dbj@dbj.org
description: Application Architecture Decision Record
statuses:
# tbd == To Be Decided
  - tbd
  - doing
  - done
# "not started", or "skip it for now"
  - tbd
# This AADR
status: done
uid: 2026-12-25-assets-embedding
---

<h1>Embedding the Assets</h1>

- [Discovered legacy architecture](#discovered-legacy-architecture)
- [Decisions](#decisions)
- [Architecture](#architecture)
- [What stays out of scope](#what-stays-out-of-scope)
- [Consequences](#consequences)

- Diagramming
  - spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
  - tool to be used: drawio

## Discovered legacy architecture

- UI icons are `IMG_Load(path)`'d from `assets/icons/...` the first time each element needs a texture (`init_element_textures()` in `renderer.c`, plus `tab_bar.c`/`address_bar.c`/`settings.c`/the window icon). This needs `assets/` beside the executable; a missing file silently shows no icon, already tolerated.
- `pictures.c` already decodes a page image from memory (`SDL_RWFromConstMem` + `IMG_Load_RW`), never from a path -- an existing mechanism this decision reuses.
- No help page exists today, and F1 is unbound (`src/browser/events.c`).

## Decisions

Assets (icons, and a new help page) are embedded with C23 `#embed` instead of read from disk, owned by one new singleton, `assets_t`, instead of scattered literal paths.

`gcc-15`, already this project's compiler, accepts `#embed` as-is (verified: a byte array built from it matches the source file's size exactly).

**Reason**: these files are fixed content shipped with the binary. Reading them from disk buys nothing but a dependency -- `assets/` has to sit beside the executable -- that `#embed` removes for this closed set of files, with one owner instead of one literal path per call site.

## Architecture

![Today: each UI icon is IMG_Load'd from assets/icons/ by path at run time, and there is no help page. Decided: a new assets_t singleton owns the icon set and the help page as #embed'd byte arrays; it serves icon textures through the same decode pair pictures.c already uses, and serves the help page's bytes to a new tab opened on F1, through the existing HTML parse/layout pipeline every page already goes through.](embeded_assets.drawio.png)

Diagram source: [embeded_assets.drawio](embeded_assets.drawio)

`assets_t`: one process-wide singleton, reached through a private factory function -- same shape as `app_t`/`tab_bar_t`. It caches each icon's decoded texture by id, and hands back the help page's bytes. No caller ever needs the singleton's pointer itself, so its type and factory stay private to one `.c` file; still plain functions, no function pointers.

Icons keep their existing decode mechanism (`SDL_RWFromConstMem` + `IMG_Load_RW`, as `pictures.c` already uses) -- only the source of the bytes changes. The help page is new behavior, not a new mechanism: F1 opens a new tab (`tab_bar_add()`) whose page is built from the embedded bytes through the same HTML pipeline every page already goes through.

A proof of concept, [`assets_poc/`](assets_poc/), builds and runs this shape against a real SDL2 window and a real `#embed`. It confirmed the singleton only needs to cache decoded textures -- the embedded byte arrays themselves stay function-local statics -- and surfaced one lifecycle rule to keep: cached textures are torn down before their renderer, and loading must be safe to call again, so a lost-device reset can recover without restarting the process.

The icon half is implemented: `src/renderer/assets.c`/`include/renderer/assets.h` hold `assets_t` and `asset_image_id_t` (one value per UI icon, plus the two splash images below); `border_icons`, `search_icons` and `settingsIcons` (`tab_bar.c`/`address_bar.c`/`settings.c`) now initialize with an `idN` enum value per slot instead of a `srcN` path string, and `init_icon_elms()` (`renderer.c`) asks `assets_image_texture()` for each, in place of the old `init_image_elms()`/`IMG_Load(path)` pair. `settingsText` (literal UI labels, not icons) is untouched.

The help page is implemented too: `assets/html/help.html`, `#embed`'d by `assets_help_page_html()` (`assets.c`/`include/renderer/help_page.h` -- no SDL dependency, unlike the icon/image API, so `browser/tabs.c` can use it without pulling SDL into a layer that never needed it). F1 (`browser/events.c`) opens a new tab navigated to the sentinel src `HELP_PAGE_URL`; `load_tab()` (`browser/tabs.c`) recognizes that src and hands back a fresh heap copy of the embedded bytes instead of calling `fetch_url_sync()` -- everything past that point (DOM parse, layout, render) is the same pipeline any other page goes through.

The same cache now also holds the two `assets/speculator/` splash images, since they are `#embed`'d bytes decoded on demand exactly like an icon: `ASSET_IMAGE_SPLASH_TRANSPARENT` is drawn centered on a tab that has never been navigated (`render_page()`, `page.c`), and is also the window icon (`assets_image_surface()`, a second accessor returning an un-cached `SDL_Surface*` for the one caller -- `SDL_SetWindowIcon` -- that needs raw pixels before any renderer exists to cache a texture against). The "Home" tab no longer auto-navigates to `home_url` at startup; the user reaches it by clicking the address bar's home icon, as before.

## What stays out of scope

- `pages/`'s own test-page images -- exercise the page-rendering pipeline like any web page would, unaffected.
- Any `file://` or `http(s)://` page image reached while browsing -- `pictures.c` is untouched by this decision.
- `pages/*.html` and `assets/*.css` themselves -- markup and stylesheets, not `#embed` candidates.
- The help page's own content -- markup and text only, no images, nothing dynamic.

## Consequences

- The binary becomes self-contained for its own chrome and help page: copied without `assets/icons/`, everything still renders and F1 still works.
- `assets/icons/` and the help page's source stay in the repository regardless -- still `assets_t`'s source, and `pages/`'s test pages still read their own copies from disk.
- Renaming or moving an embedded file becomes a compile error instead of a silently missing texture -- a stricter, earlier failure.
- Binary size grows by roughly the combined asset size; not measured yet, expected small.
- F1 now works: a new tab, the embedded help page's content rendered through the normal pipeline.

---

(c) 2026 by dbj@dbj.org | MIT license
