---
version: 0.2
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
status: doing
uid: 2026-12-25-assets-embedding
---

<h1>Embedding the Assets</h1>

- [Decision and reason](#decision-and-reason)
- [Context](#context)
- [Architecture](#architecture)
- [What stays out of scope](#what-stays-out-of-scope)
- [Consequences](#consequences)

- Diagramming
  - spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
  - tool to be used: drawio

## Decision and reason

Yes, for two things, both fixed and known at build time:

- The browser's own UI icon set -- everything `tab_bar.c`, `address_bar.c` and `settings.c` load today by a literal `"assets/icons/....png"` path, plus the window icon `renderer.c` loads the same way.
- A new help page, reached by pressing **F1**, opened in a new tab.

Both are embedded with C23 `#embed` instead of read from disk at startup, and both are owned by one new singleton, `assets_t`, rather than being scattered literal paths.

`gcc-15`, already this project's compiler, accepts `#embed` as-is (verified directly: a byte array built from it is exactly the source file's size). Nothing about the toolchain needs to change for this decision to be actionable.

Reason: every one of these files is fixed content that ships with the binary and never varies per page or per run. Reading it from disk at startup buys nothing but a dependency -- `assets/` has to be found beside the executable -- that `#embed` removes outright for this closed set of files. Giving that embedded data one owner, instead of one literal path per call site, is the same reasoning CLAUDE.md already applies to `app_t` and `tab_bar_t`: one process-wide instance, reached through a factory function, instead of the data being re-derived or re-opened at each use.

## Context

Today, `init_element_textures()` (`src/renderer/renderer.c`) calls `IMG_Load(path)` against each literal icon path the first time a UI element needs its texture; `renderer.c`'s own window-icon setup calls `IMG_Load("assets/icons/app_icon.png")` the same way. Both assume the process's current working directory is the repository root (`dbj_chdir_project_root()`, already required for `pages/`) and that `assets/` is physically present there. A binary copied elsewhere without its `assets/` folder does not crash -- `init_element_textures()` already tolerates a failed load by leaving that texture unset -- it just silently shows no icon.

Separately, and already in place: a network-fetched page image (`src/browser/pictures.c`) is never read by path at all -- it arrives as bytes in memory and is decoded with `SDL_RWFromConstMem()` + `IMG_Load_RW()`. `#embed` produces exactly that shape, a byte array known at compile time, so the UI icon set can be decoded through the very same pair of calls `pictures.c` already uses, nothing new.

There is no help page today, and F1 is unbound (`src/browser/events.c`, where the other global shortcuts such as Ctrl+E are handled, has no case for it).

## Architecture

![Today: each UI icon is IMG_Load'd from assets/icons/ by path at run time, and there is no help page. Decided: a new assets_t singleton owns the icon set and the help page as #embed'd byte arrays; it serves icon textures through the same decode pair pictures.c already uses, and serves the help page's bytes to a new tab opened on F1, through the existing HTML parse/layout pipeline every page already goes through.](embeded_assets.drawio.png)

Diagram source: [embeded_assets.drawio](embeded_assets.drawio)

**`assets_t`**: one process-wide singleton, reached through a factory function -- the same shape as `app_t`/`tab_bar_t` (zero-initialized, function-local static storage, returned by address; only a factory method). A small proof of concept (`assets_poc/sdl_app/`, see below) builds and runs this shape against a real SDL2 window and confirms two things the original version of this record only asserted:

- The struct itself only needs to hold the one thing that has to survive between calls: a decoded-texture cache, indexed by an `asset_id_t` enum (a C23 enum with a fixed underlying type). The `#embed`-produced byte arrays do *not* need to live in the struct -- a `static const` array has program-lifetime storage wherever it is written, so each one stays a function-local static inside the one function that decodes it, and the struct never holds raw bytes at all. The same reasoning covers the help page's byte span: it only needs to be a function-local static in the function that hands it back.
- Because every external caller only ever needs "the texture for this id" or "the help page's bytes", nothing outside ever needs the `assets_t *` pointer itself -- so, unlike `tab_bar_t`, the struct's definition and its factory function stay private to one `.c` file, and the header declares only the id enum and the handful of functions that use them. This is tighter than `tab_bar_t`'s pattern, not a different one: still a plain function per operation, still no function pointers, just with nothing to thread through callers because there is no caller-visible state to thread.

No new decoding mechanism is introduced for icons: the only change is where the bytes come from before they reach `SDL_RWFromConstMem()` -- an embedded array instead of a path given to `IMG_Load()`. The proof of concept uses SDL2's own `SDL_LoadBMP_RW` on two placeholder `.bmp` files rather than `IMG_Load_RW` on `.png`, purely to keep the standalone demo free of an SDL_image dependency; the real icon set stays PNG, decoded with `IMG_Load_RW`, exactly as `pictures.c` already does.

The help page is new behavior, not a new mechanism either: F1 opens a new tab the same way any other new tab opens (`tab_bar_add()`), and that tab's page is built from the embedded bytes through the same HTML parse/layout pipeline every fetched or local page already goes through.

One lifecycle rule the proof of concept surfaced and that the real integration must keep: the cached textures must be torn down before the `SDL_Renderer` that owns them is destroyed, and the loading function must be safe to call a second time (it tears down any previous textures first) so a lost-device event (`SDL_RENDER_DEVICE_RESET`, seen on some Direct3D setups) can reload everything without restarting the process.

**Proof of concept**: [`assets_poc/sdl_app/`](assets_poc/sdl_app/) -- a standalone, four-file SDL2 program (`main.c`, `app.c`/`app.h`, `assets.c`/`assets.h`) with its own minimal `app_t` event loop, built and run with `gcc-15 -std=c23`. It exists only to prove the `assets_t` shape above against a real window and a real `#embed`; it does not use and is not wired into Speculator's own `app_t`/`tab_bar_t`/event loop, and is not itself a help page or an icon set -- nothing here is meant to be copied in as-is.

## What stays out of scope

- `pages/`'s own test-page images (`assets/icons/*` as referenced by `tablegrinder.html` and the other bundled test pages) -- these exist to exercise the page-rendering pipeline as any web page would, not as the browser's own interface, and must keep loading the way a real page's images do.
- Any `file://` or `http(s)://` page image reached while browsing -- unaffected; `pictures.c` is untouched by this decision.
- `pages/*.html` and `assets/*.css` themselves -- markup and stylesheets, not a candidate for `#embed`, which only ever produces a byte array.
- The help page's own content: markup and text only, written once, with no images of its own and nothing dynamic.

## Consequences

- The binary becomes self-contained for its own chrome and its help page: copied without `assets/icons/`, every tab-bar, address-bar, settings-panel and window icon still renders, and F1 still opens a working help page.
- `assets/icons/` and the help page's source stay in the repository regardless -- they are still `assets_t`'s source, and `pages/`'s test pages still read their own icon copies from disk.
- Renaming or moving one of the embedded files becomes a build-time change (the `#embed` directive's path no longer resolves, a compile error) instead of a run-time one (a silently missing texture) -- a stricter, earlier failure for this one set of files.
- Binary size grows by roughly the icon set's and the help page's combined size; no measurement taken yet, expected to be small.
- Not yet done, left to whoever carries this out: the real icon set's and the help page's actual `#embed` directives, which translation unit `assets_t` lives in, how the existing call sites are changed to use it, and the help page's own content. The proof of concept validates the singleton's shape and lifecycle, not the integration into Speculator's own code.

---

(c) 2026 by dbj@dbj.org | MIT license
