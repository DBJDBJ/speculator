# Santra

Santra was experimental browser written in C with SDL2. Code was very naive, to put it mildly.

DBJ wants to use Claude Cod and instruct it to refactor it into: 

1. C23 code
2. using modern resilient idioms
   1. type delimited unions
   2. result type based on type delimited unions
   3. using native defer
   4. relaying as much as possible on stack vs heap  


Santra author claims it reads HTML, applies a subset of CSS, and draws text and boxes in a desktop window. The bundled pages make it easy to try the renderer and work on the parser or layout engine offline.

## Quick start

On Debian or Ubuntu, install the build dependencies.

```sh
sudo apt install build-essential libsdl2-dev libsdl2-gfx-dev libsdl2-image-dev libsdl2-ttf-dev libcurl4-openssl-dev
```

From the repository root, build and launch Santra.

```sh
make run
```

The first tab opens a bundled example. Press **Ctrl+E**, enter `file://pages/default0.html`, and press **Enter** to try a page with a linked stylesheet. Press **Ctrl+Shift+C** to copy the parsed HTML and its collected stylesheets.

## Rendering support

Santra covers a subset of HTML and CSS for static pages. It handles inline and linked stylesheets, tag, class, and ID selectors, text wrapping, block layout, and experimental flex layout. JavaScript execution, CSS Grid, and web page image rendering are outside the current implementation. The bundled pages are the most reliable starting point for exploring what renders today.

## Documentation

- [User guide](docs/usage.md) covers setup, keyboard shortcuts, sample pages, and troubleshooting.
- [Developer guide](docs/development.md) explains the source tree, rendering pipeline, memory ownership, and how to verify a change.
- [Contributing](CONTRIBUTING.md) describes how to report bugs and prepare a pull request.

---

_This is Santra's original project-instructions file, archived for history when the project was renamed to **Speculator**. See the [repository root CLAUDE.md](../CLAUDE.md) for the current, active instructions — the refactor directive above is restated there. The code this document describes (`src/`, `include/`, `Makefile`, `pages/`, `assets/`) still lives at the repository root, unchanged._
