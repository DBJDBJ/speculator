---
version: 0.1
author: dbj@dbj.org
description: Logical Architecture Decision Record (LADR)
statuses:
# tbd == To Be Decided
  - tbd
  - doing
  - done
# "not started", or "skip it for now"
  - none
# This LADR
status: tbd
uid: 2027-01-02-layout-engine-options
---

Caveat Emptor: by `tbd` in here we mean: the options are found and compared, and one is recommended. Nothing is decided.

# Layout engine options

- [Layout engine options](#layout-engine-options)
  - [Recommendation](#recommendation)
  - [Options](#options)
  - [What is missing in our layout](#what-is-missing-in-our-layout)
  - [The deciding question](#the-deciding-question)
  - [Basis](#basis)

Speculator has its own rendering and layout. Its structure is now clean; the job left is to make DOM → layout → rendering good and fast, with zoom in/out as the sign that it is. Do we replace them, or use FOSS bits and pieces?

## Recommendation

Keep our own layout (A), and take in C pieces only where a gap justifies one (B, C). No option gives a finished layout engine in C that can just be plugged in.

## Options

| | Option | Language, licence | Replaces | Fixes layout? | Fits our rules? | Verdict |
|---|---|---|---|---|---|---|
| A | Finish our own | C23, MIT | nothing | Yes, one feature at a time | Yes | **Go** |
| B | [Lexbor](https://github.com/lexbor/lexbor) | C99, Apache 2.0 | `dom_parse.c` (637 lines), part of `src/css` | No: its layout and fonts are still in progress | Yes | Hold, as the [malformed HTML AADR](../application/media_errors/malformed_html.md) says |
| C | HarfBuzz + libunibreak | C API, permissive | parts of `inline_layout.c` (497 lines) | Text only: shaping and line breaks | Yes | Only if non-Latin text is needed |
| D | [LibCSS](https://www.netsurf-browser.org/projects/libcss/) | C99, MIT | most of `src/css` (3,037 lines) | No | Yes | No: no `var()` support was found, and we have it |
| E | [Yoga](https://github.com/facebook/yoga) | C++20, C API, MIT | flex and grid (862 lines) | No: no tables, floats or text lines | Partly | No: we already have these |
| F | [NetSurf](https://www.netsurf-browser.org/)'s layout | C, GPL v2 | layout | Yes | Licence conflicts with our MIT | No: it is the browser's own engine, not a library |
| G | [PlutoBook](https://github.com/plutoprint/plutobook) | C++, C API, MPL 2.0 | parser, CSS, layout, painting | Yes, except grid | Partly | No: made for paged output, and its C API has no links or hit-testing |
| H | [litehtml](https://github.com/litehtml/litehtml) | C++17, BSD | parser, CSS, layout (about 5,800 lines, 45% of `src`) | Yes: tables, floats, flex, grid | No: classes, virtual calls, exceptions | The only real replacement |

## What is missing in our layout

| Gap | State | Can a C library fill it? |
|---|---|---|
| Tables | cells are plain blocks, `tr` is faked as flex | No |
| Floats | absent | No |
| `position` | parsed, but boxes are not placed | No |
| `overflow`, `z-index` | not applied | No |
| Line breaking | only at white space and around inline boxes | Yes, libunibreak |
| Italic, monospace, `pre` | absent | Not needed, SDL_ttf and fontconfig are enough |

The biggest gaps are exactly the ones no C library fills. That leaves A or H.

## The deciding question

What is Speculator meant to be?

- **A small browser for readable pages**, as the README says: choose A. Suggested order: tables, then `position`, then floats.
- **A browser for any page on the web:** choose H, behind a thin C wrapper. That gives up "Exceptions: never", "OOP: never" and C23 for the core of the product.

Steps 2 and 3 of the [layout rethink](layout-rethink/layout_rethink.md) (LayoutWorker and the visitors) tidy the dispatch but close none of these gaps. The suggestion is to do tables before them.

## Basis

- Speculator: branch `develop` at `c75618c`, 2027-01-02. The code was read, not built or run. Line counts are of `.c` files only.
- Lexbor, LibCSS, Yoga, PlutoBook and litehtml: their source, as of 2027-01-02. None was built or tried with Speculator.
- HarfBuzz, libunibreak and NetSurf: general knowledge and public descriptions. Their source was not read.

---

(c) 2027 by Claude &amp; dbj@dbj.org | MIT license
