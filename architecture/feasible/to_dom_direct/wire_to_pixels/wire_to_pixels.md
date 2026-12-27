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
  - none
# This AADR
status: done
uid: 2026-12-26-wire-to-pixels-pipeline
---

**Is the middle tree necessary? No. Browsers skip it: their parser creates DOM nodes directly from the tokens, keeping a stack of open elements. They have to, because scripts can change the DOM while the page is still being parsed. As of
[`to_dom_direct`'s plan](../the_plan.md), row 10, 2026-12-27, Speculator doesn't either.**

<h1> Wire to pixels pipeline </h1>

- [Decision and reason](#decision-and-reason)
- [Context](#context)
- [Architecture](#architecture)
  - [Pipeline](#pipeline)
- [Previous State](#previous-state)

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
[`renderLayout`](../../../../src/renderer/layout.c)), with no file
answering "what happens, in order, from a page load to a painted
frame" on its own. [`html_element.md`](../../html_element/html_element.md),
[`entity_decoding.md`](../../entity_decoding/entity_decoding.md) and
[`supported_markup.md`](../../supported_markup/supported_markup.md) each
already document one stage, or one cross-cutting concern inside a
stage, in detail — this AADR is the map they all sit on.

## Architecture

![Six steps run in order: network fetch, parse, apply styles, build layout tree, flow, paint. Each creates or fills in the data beside it: raw bytes, the DOM tree of dom_nodes, the layout tree of LayoutNodes, and window pixels. dom_parse() builds the DOM tree directly from the HTML text, with no intermediate token list. Flow runs again on its own on window resize, and paint on every frame.](current_state.drawio.png)

Diagram source: [current_state.drawio](current_state.drawio)

### Pipeline

1. **Network fetch** — [`src/network/network.c`](../../../../src/network/network.c)
   fetches the page, and any linked stylesheet, over the wire.
   - Runs on its own thread per tab; an `atomic_bool *cancelled` flag
     lets every later stage bail out early if the tab navigates away
     or closes mid-load.
2. **Parse** — `dom_parse()`
   ([`src/HTML/dom_parse.c`](../../../../src/HTML/dom_parse.c)) builds the
   `dom_node` tree, `tab->DOM`, directly from the HTML text — no
   intermediate flat list of tokens, as browsers do, because scripts
   can change the DOM while the page is still being parsed.
   - Strict, not repaired as a browser would be: malformed markup
     (an unclosed tag, more than one root element, ...) is a parse
     error. `createDOM()` ([`src/HTML/parser.c`](../../../../src/HTML/parser.c))
     turns that error into a small synthetic `<html><body>...</body></html>`
     page via `errorPage()` ([`src/network/network.c`](../../../../src/network/network.c),
     the same mechanism a failed fetch already used) and runs it back
     through this same pipeline, rather than opening a separate render
     path for failure.
   - Builds each element's `HtmlElement` tag here too
     (`htmlElementFromName()`, see
     [`html_element.md`](../../html_element/html_element.md)), so every
     later stage switches on `element.html.enum_` instead of
     re-deriving the tag's kind from its name string.
   - Right after a successful parse, `createDOM()`'s own
     `collectResources()` walks the whole tree once, in document
     order: fetching linked stylesheets and `<img>` content, decoding
     an inline `<svg>`'s own markup (via `dom_node`'s own raw source
     span, `element.outer` — no source-text cursor needed, since
     `dom_parse()` already handles self-closing tags correctly), and
     rendering the page title. One pass over the finished tree, where
     the old tokenizer-era pipeline did the same work interleaved with
     tokenizing, token by token.
3. **Apply styles** — `applyStyles()`/`parseStyle()`
   ([`src/CSS/style.c`](../../../../src/CSS/style.c)) walk the built DOM
   once, cascading inherited properties (font size, colour, ...) and
   per-tag-kind defaults into each node's own `style` field.
   - Reads the stylesheet text stage 2 already collected; nothing is
     fetched here.
4. **Build layout tree** — `buildLayout()`
   ([`src/HTML/layout_tree.c`](../../../../src/HTML/layout_tree.c)) walks
   the now-styled DOM and builds a parallel tree, `tab->LAYOUT` — one
   `LayoutNode` per `dom_node` ([`layout.h`](../../../../include/HTML/layout.h)),
   holding box geometry and, for text, line-broken words.
5. **Flow (box model)** — `BFCLayout()`
   ([`src/HTML/layout.c`](../../../../src/HTML/layout.c)) fills in each
   `LayoutNode`'s real `x`/`y`/`w`/`h`.
   - Runs once right after stage 4, and again on its own — without
     rebuilding the `LayoutNode` tree — whenever the window resizes
     ([`src/browser/events.c`](../../../../src/browser/events.c)'s resize
     handler).
6. **Paint** — `renderLayout()`
   ([`src/renderer/layout.c`](../../../../src/renderer/layout.c)) walks
   `tab->LAYOUT` every frame and draws it.
   - Never touches `DOM`, never rebuilds `LAYOUT` — it only paints
     what stages 1 through 5 already produced.
   - Lazily turns a decoded `<img>`/`<svg>` surface into a texture on
     first paint, the same pattern
     [`src/HTML/inline_layout.c`](../../../../src/HTML/inline_layout.c)
     already uses per word of text — texture creation needs the
     renderer, which only this, the main thread, owns.

## Previous State

This is the pipeline [the `to_dom_direct` plan](../the_plan.md) replaced,
rows 5 through 9, done 2026-12-27: a separate tokenize stage, and a
`buildDOM()` that turned that flat token list into the tree (synthesizing
`<html>`/`<head>`/`<body>` when the source had none, and gathering
stylesheet/image/svg/title resources token by token as it went, rather
than in one pass afterward). Kept here, unremoved, as the record of what
was decided and why — maintenance, the longest part of a software's
life, needs that history on hand.

![Seven steps run in order: network fetch, tokenize, build DOM, apply styles, build layout tree, flow, paint. Each creates or fills in the data beside it: raw bytes, a list of ItemNodes, the DOM tree of TagNodes, the layout tree of LayoutNodes, and window pixels. ItemNodes have no hierarchy, so buildDOM rebuilds it with one parent cursor. Flow runs again on its own on window resize, and paint on every frame.](previous_state.drawio.png)

Diagram source: [previous_state.drawio](previous_state.drawio)

---

(c) 2026 by dbj@dbj.org | MIT license
