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

Right now, leave the inherited code exactly where it is — `src/`, `include/`, `Makefile`, `pages/`, and `assets/` all stay in place at the repository root, unchanged — so it can still be built and tried before any refactor work starts. Santra's own documentation, contribution guide, license, and screenshots are archived under [santra_inheritance/](santra_inheritance/); nothing under `src/`, `include/`, `Makefile`, `pages/`, or `assets/` moved.

## Quick start

On Debian or Ubuntu, install the build dependencies.

```sh
sudo apt install build-essential libsdl2-dev libsdl2-gfx-dev libsdl2-image-dev libsdl2-ttf-dev libcurl4-openssl-dev
```

From the repository root, build and launch it.

```sh
make run
```

Every tab, including the first, opens blank. Press **Ctrl+E**, enter `file://pages/default0.html`, and press **Enter** to try a page with a linked stylesheet. Press **Ctrl+Shift+C** to copy the parsed HTML and its collected stylesheets.

## Rendering support

Speculator covers a subset of HTML and CSS for static pages. It handles inline and linked stylesheets, tag, class, and ID selectors, text wrapping, block layout, and experimental flex layout. JavaScript execution, CSS Grid, and web page image rendering are outside the current implementation. The bundled pages are the most reliable starting point for exploring what renders today.

## Documentation

- [User guide](santra_inheritance/docs/usage.md) covers setup, keyboard shortcuts, sample pages, and troubleshooting.
- [Developer guide](santra_inheritance/docs/development.md) explains the source tree, rendering pipeline, memory ownership, and how to verify a change.
- [Contributing](santra_inheritance/CONTRIBUTING.md) describes how to report bugs and prepare a pull request.
