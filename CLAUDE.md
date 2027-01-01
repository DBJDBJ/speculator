# Speculator

DBJ browser.

Speculator is the new name for this project, continuing on from **Santra**. The Latin *speculator* means "scout" — one who observes and reports back.

DBJ wants to use Claude Code to refactor the inherited C code into:

1. C23 code
2. using modern resilient idioms
   1. type delimited (tagged) unions
   2. a result type based on tagged unions
   3. native `defer`
   4. relying on the stack over the heap as much as possible

Right now, leave the inherited code exactly where it is — `src/`, `include/`, `Makefile`, `pages/`, and `assets/` all stay in place at the repository root, unchanged — so it can still be built and tried before any refactor work starts.

## Quick start

On Debian or Ubuntu, install the build dependencies.

```sh
sudo apt install build-essential libsdl2-dev libsdl2-gfx-dev libsdl2-image-dev libsdl2-ttf-dev libcurl4-openssl-dev libfontconfig-dev libsqlite3-dev
```

From the repository root, build and launch it.

```sh
make run
```

Every tab, including the first, opens blank. Press **Ctrl+O**, enter `file://pages/chapter.html`, and press **Enter** for a page of links to the bundled rendering-feature test pages — including one with a linked stylesheet. Press **Ctrl+Shift+C** to copy the parsed HTML and its collected stylesheets.

## Rendering support

Speculator covers a subset of HTML and CSS for static pages. It handles inline and linked stylesheets, tag, class, and ID selectors, text wrapping, block layout, flex layout, a [subset of CSS Grid](architecture/feasible/application/css_grid/css_grid.md), and web page images (`render_images` in `bin/speculator.ini`). JavaScript execution is outside the current implementation. The bundled pages are the most reliable starting point for exploring what renders today.

## Coding Development Principles

## Primary objective

Never "code first, hope for the best." Before writing or changing code
in this repo, work out the design/approach and check it against the
requirements and the core principles below — then implement. Do not start editing code to explore an idea; explore in discussion.

Design can include diagrams. Use simple diagrams — top-level
only (data/tag shapes, dispatch flow, module relationships), not a
line-by-line mapping of the diagram to the code or back. A diagram that
tries to mirror the code exactly has failed at being a diagram.

All diagrams, sequence diagrams included, are made with draw.io. No other diagramming tool is used.

## DBJ Taxonomy

We are enjoying clear positioning in the Info Space, thanks to the omni-presence of [DBJ Taxonomies](https://method.dbj.org/taxonomy_core.html). Thus we know where is the content in the information space. What part of the landscape it solves.

## Toolchain 

Is defined in user scope claude.md. If not found stop and inform the user.

## Core coding principles

These apply across the whole repo. This is the single place they are
defined — do not restate or fork them in per-folder readmes; link back
here instead.

1. Only default constructors
2. Only factory methods
3. Only user-defined types
4. Exceptions: never
5. OOP: never
6. Data > Domain (this is for coding in general, has nothing to do with HTML DOM tree )
7. Primary language: C23
8. Use `defer` statements wherever possible
9. Every array parameter, on every function including `main`, must use
   the C23 `static` + size-expression form — e.g.
   `char *argv[static argc + 1]`, not `char **argv` or `char argv[]`.
   Note the element type still has to satisfy the compiler's
   requirements for that function (`main`'s second parameter must stay
   compatible with `char **`, so it's `char *argv[static ...]`, an array
   of pointers, not `char argv[static ...]`, an array of `char`).

## Working conventions

- Code style: plain ISO C23 
  - no OOP idioms — no vtables,
  - no `this`, no inheritance. The whole point of these examples is explicit tagged unions with an exhaustive `switch`.
  - Function pointers are not OOP. "No vtables" means no dynamic dispatch tied to
    a type tag or an inheritance hierarchy. A struct may hold its own operations
    as function pointer members when each has a single implementation, assigned
    once and never reassigned. The struct stays fully visible: no separate
    `..._api_t` table, no opaque type. A function pointer still earns its place
    only when more than one implementation could ever sit behind it; when there
    is exactly one instance of a struct in the whole process, a plain function
    taking that instance as an explicit `self` parameter does the same job
    without an indirect call through a struct field that could be null — see
    `tab_bar_t` below, corrected from an earlier, function-pointer draft once
    that's what it turned out to be.
    - `app_t`, the one process-wide instance, reached through `app_instance()`:
      zero-initialized storage (a function-local static, returned by address —
      only a factory method, nothing more), holding just page storage
      (`page_array_t`, lazily allocated on first use). No tab function, and
      no `tab_bar_t`, is declared here at all. See
      `include/browser/app_t.h`/`src/browser/app_t.c`.
    - `tab_bar_t`, the open-tab collection, which one is current, and nothing
      else — plain data, no function pointers. Every tab operation
      (`tab_bar_add()`, `tab_bar_current()`, `tab_bar_first()`, ... — nowhere
      on `app_t`) is a plain function taking the one `tab_bar_t *` as `self`,
      which callers get from `tab_bar_instance()` once per function and pass
      down. `tab_bar_instance()`'s own storage is a function-local static, the
      same shape `app_instance()` uses one level down, needing nothing wired
      from `main()`. No mutex: nothing in the browser layer is touched by more
      than one thread at a time any more (the event-driven main loop owns all
      of it; background threads only ever post a wake, see
      `architecture/feasible/application/application_structure/application_structure.md`).
      Dropping a mutex on the strength of "nothing reaches this from another
      thread today" is still a claim about a multi-threaded program, so
      `tab_bar_instance()` checks it, in debug builds only, against the thread
      that made its first call, and calls `DBJ_FATAL_LOG` if it is ever
      reached from another — a release build skips the check entirely, not
      just its consequence. `tab_bar_add()` can fail (no free slot, or its
      title/logo texture couldn't be built), so it returns a result instead of
      silently doing nothing — see `include/browser/tabbar.h`/
      `src/browser/tabbar.c`.
    - `page_t`, one per loaded document, wired by `page_init()`. Its own
      operations are still function pointer members, from before this
      distinction was drawn — each still has exactly one implementation, so
      the same question `tab_bar_t` answered applies here too, just not yet
      asked. See `include/browser/page.h`/`src/browser/page.c`.

    Exception: the interface of a replaceable library, such as the cache. It
    hides what is behind it, so opaque types are allowed there. See
    `architecture/feasible/application/cache_storage/cache_storage.md`.
- Never add a `default` case to a `switch` over an enum/tag in these
  examples — the missing `default` is intentional, so `-Werror` can
  catch unhandled enum variants at compile time. Build with
  `-Wswitch-enum`, not merely the `-Wswitch` that `-Wall` implies:
  `-Wswitch` falls silent as soon as a `default` is present, so it
  cannot enforce this rule, while `-Wswitch-enum` names every unlisted
  enum value either way.
- Keep functions in the "storage + params in, result out" shape used
  throughout — no hidden state, no methods on structs.
- Don't introduce abstractions, helper layers, or generalization beyond
  what the context requires. These are teaching examples, not a
  library.
- Avoid single-letter variable names (loop indices aside — `i`/`j`/`k`
  are fine). Use short words instead (`sum`, `row`, `grid`), not long
  phrases — the goal is readability during maintenance, not brevity for
  its own sake.


## Document versioning

- Every markdown file **SHOULD** (not must) carry a decimal `version:` key in its front matter:

```yaml
---
version: 0.1
---
```

- `0.1` .. `1.0` — pre-releases leading up to release 1
- `1.1` .. `2.0` — releases 1.1 through 2.0
- and so on by the same pattern

SHOULD, not MUST: skip it where this repo forbids front matter, and where front matter already exists just add the `version` key without disturbing the rest.

---

(c) 2026 by dbj@dbj.org | MIT license