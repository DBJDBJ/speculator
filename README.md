# Speculator

DBJ browser.

Speculator is the new name for this project, continuing on from **Santra**. The Latin *speculator* means "scout" — one who observes and reports back. The codebase, build, and bundled pages are unchanged for now: `src/`, `include/`, `Makefile`, `pages/`, and `assets/` stay exactly where they were so the project keeps building while the rename and any further changes happen around it.

Santra's own documentation, contribution guide, license, and screenshots are preserved under [santra_inheritance/](santra_inheritance/).

![Santra rendering a bundled example page](santra_inheritance/screenshots/Screenshot%20from%202026-09-06%2018-23-33.png)

[Watch the demo](santra_inheritance/screenshots/santra.gif)

## Quick start

On Debian or Ubuntu, install the build dependencies.

```sh
sudo apt install build-essential libsdl2-dev libsdl2-gfx-dev libsdl2-image-dev libsdl2-ttf-dev libcurl4-openssl-dev
```

From the repository root, build and launch it.

```sh
make run
```

The first tab opens a bundled example. Press **Ctrl+E**, enter `file://pages/default0.html`, and press **Enter** to try a page with a linked stylesheet. Press **Ctrl+Shift+C** to copy the parsed HTML and its collected stylesheets.

## Rendering support

Speculator covers a subset of HTML and CSS for static pages. It handles inline and linked stylesheets, tag, class, and ID selectors, text wrapping, block layout, and experimental flex layout. JavaScript execution, CSS Grid, and web page image rendering are outside the current implementation. The bundled pages are the most reliable starting point for exploring what renders today.

## Documentation

- [User guide](santra_inheritance/docs/usage.md) covers setup, keyboard shortcuts, sample pages, and troubleshooting.
- [Developer guide](santra_inheritance/docs/development.md) explains the source tree, rendering pipeline, memory ownership, and how to verify a change.
- [Contributing](santra_inheritance/CONTRIBUTING.md) describes how to report bugs and prepare a pull request.

## License

Speculator inherits Santra's [MIT license](santra_inheritance/LICENSE). The bundled [Poppins](assets/Poppins/OFL.txt) and [Montserrat](assets/Montserrat/OFL.txt) fonts use the SIL Open Font License.
