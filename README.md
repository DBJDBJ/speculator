# Speculator

DBJ browser.

Speculator Browser is continuing on from **Santra**. The Latin *speculator* means "scout" — one who observes and reports back. 

## Quick start

On Debian or Ubuntu, install the build dependencies.

```sh
sudo apt install build-essential libsdl2-dev libsdl2-gfx-dev libsdl2-image-dev libsdl2-ttf-dev libcurl4-openssl-dev
```

From the repository root, build and launch it.

```sh
make run
```
Binaries, log's and ini's are in the bin folder.

## Rendering support

Speculator covers a subset of HTML and CSS for static pages. It handles inline and linked stylesheets, tag, class, and ID selectors, text wrapping, block layout, and experimental flex layout. JavaScript execution, CSS Grid, and web page image rendering are outside the current implementation. The bundled pages are the most reliable starting point for exploring what renders today.

## Documentation

- [User guide](santra_inheritance/docs/usage.md) covers setup, keyboard shortcuts, sample pages, and troubleshooting.
- [Developer guide](santra_inheritance/docs/development.md) explains the source tree, rendering pipeline, memory ownership, and how to verify a change.
- [Contributing](santra_inheritance/CONTRIBUTING.md) describes how to report bugs and prepare a pull request.

## License

Speculator inherits Santra's [MIT license](santra_inheritance/LICENSE). The bundled [Poppins](assets/Poppins/OFL.txt) and [Montserrat](assets/Montserrat/OFL.txt) fonts use the SIL Open Font License.
