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
  - none
# This AADR
status: done
uid: 2026-12-26-wire-to-pixels-pipeline
---

**Is the middle tree necessary? No. Browsers skip it: their parser creates DOM nodes directly from the tokens, keeping a stack of open elements. They have to, because scripts can change the DOM while the page is still being parsed.
**

<h1> Wire to pixels pipeline </h1>

- [Decision and reason](#decision-and-reason)
- [Context](#context)
- [Architecture](#architecture)
  - [Pipeline](#pipeline)
- [Future State](#future-state)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

Write down, in one file, the fixed sequence by which bytes received
over the wire become the pixels painted into the window. The sequence
itself is not a new decision — it is already how `src/` works, spread
across six files' worth of comments and function names — only putting
it in one place, as a numbered pipeline, is new.

## Context

Nothing in `src/` currently names this sequence as a single thing.
Each stage is documented, if at all, where it lives
([`createDOM`](../../../../src/HTML/parser.c),
[`buildLayout`](../../../../src/HTML/layout_tree.c),
[`renderLayout`](../../../../src/renderer/page.c)), with no file
answering "what happens, in order, from a page load to a painted
frame" on its own. [`html_element.md`](../../html_element/html_element.md),
[`entity_decoding.md`](../../entity_decoding/entity_decoding.md) and
[`supported_markup.md`](../../supported_markup/supported_markup.md) each
already document one stage, or one cross-cutting concern inside a
stage, in detail — this AADR is the map they all sit on.

## Architecture

![Seven steps run in order: network fetch, tokenize, build DOM, apply styles, build layout tree, flow, paint. Each creates or fills in the data beside it: raw bytes, a list of ItemNodes, the DOM tree of TagNodes, the layout tree of LayoutNodes, and window pixels. ItemNodes have no hierarchy, so buildDOM rebuilds it with one parent cursor. Flow runs again on its own on window resize, and paint on every frame.](current_state.drawio.png)

Diagram source: [current_state.drawio](current_state.drawio)

### Pipeline

1. **Network fetch** — [`src/network/network.c`](../../../../src/network/network.c)
   fetches the page, and any linked stylesheet, over the wire.
   - Runs on its own thread per tab; an `atomic_bool *cancelled` flag
     lets every later stage bail out early if the tab navigates away
     or closes mid-load.
2. **Tokenize** — `tokenizeHTML()`
   ([`src/HTML/tokenizer.c`](../../../../src/HTML/tokenizer.c)) turns the
   raw HTML text into a flat list of `ItemNode` tokens: tag open, tag
   close, or text.
   - `<script>` content is the one raw-text special case
     (`isScript`): its body is captured as one token instead of being
     tokenized as nested tags.
3. **Build DOM** — `buildDOM()`
   ([`src/HTML/parser.c`](../../../../src/HTML/parser.c)) turns the token
   list into the `TagNode` tree, `tab->DOM` — the browser's own
   in-memory DOM for that page.
   - Synthesizes `<html>`/`<head>`/`<body>` when the source has none
     (a page that starts straight with `<title>` or `<p>`); a page
     that already opens with `<!doctype>`/`<html>`/`<head>`/`<body>`
     is untouched.
   - Builds each node's `HtmlElement` tag here too
     (`htmlElementFromName()`, see
     [`html_element.md`](../../html_element/html_element.md)), so every
     later stage switches on `element.enum_` instead of re-deriving
     the tag's kind from its name string.
   - `collectStylesheet()` gathers inline `<style>` text and fetched
     `<link rel="stylesheet">` content as it goes, ready for stage 4.
4. **Apply styles** — `applyStyles()`/`parseStyle()`
   ([`src/CSS/style.c`](../../../../src/CSS/style.c)) walk the built DOM
   once, cascading inherited properties (font size, colour, ...) and
   per-tag-kind defaults into each node's own `style` field.
   - Reads the stylesheet text stage 3 already collected; nothing is
     fetched here.
5. **Build layout tree** — `buildLayout()`
   ([`src/HTML/layout_tree.c`](../../../../src/HTML/layout_tree.c)) walks
   the now-styled DOM and builds a parallel tree, `tab->LAYOUT` — one
   `LayoutNode` per `TagNode` ([`layout.h`](../../../../include/HTML/layout.h)),
   holding box geometry and, for text, line-broken words.
6. **Flow (box model)** — `BFCLayout()`
   ([`src/HTML/layout.c`](../../../../src/HTML/layout.c)) fills in each
   `LayoutNode`'s real `x`/`y`/`w`/`h`.
   - Runs once right after stage 5, and again on its own — without
     rebuilding the `LayoutNode` tree — whenever the window resizes
     ([`src/browser/events.c`](../../../../src/browser/events.c)'s resize
     handler).
7. **Paint** — `renderLayout()`
   ([`src/renderer/page.c`](../../../../src/renderer/page.c)) walks
   `tab->LAYOUT` every frame and draws it.
   - Never touches `DOM`, never rebuilds `LAYOUT` — it only paints
     what stages 1 through 6 already produced.

## Future State

Confirmed feasible by [the html-to-DOM-direct POC](../html_to_dom_direct.md):
stages 2 and 3 above — tokenize and build DOM — collapse into one. There
is no intermediate flat list of `ItemNode` tokens; `dom_parse()` builds
the `dom_node` tree directly from the HTML text, as browsers do, because
scripts can change the DOM while the page is still being parsed.

![Six steps run in order: network fetch, parse, apply styles, build layout tree, flow, paint. Each creates or fills in the data beside it: raw bytes, the DOM tree of dom_nodes, the layout tree of LayoutNodes, and window pixels. dom_parse() builds the DOM tree directly from the HTML text, with no intermediate token list. Flow runs again on its own on window resize, and paint on every frame.](future_state.drawio.png)

Diagram source: [future_state.drawio](future_state.drawio)

---

(c) 2026 by dbj@dbj.org | MIT license
