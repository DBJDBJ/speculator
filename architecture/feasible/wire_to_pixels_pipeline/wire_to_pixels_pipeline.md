---
version: 0.1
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

<h1> Wire to pixels pipeline </h1>

- [Decision and reason](#decision-and-reason)
- [Context](#context)
- [Architecture](#architecture)
  - [Current State](#current-state)
  - [Future State](#future-state)
  - [Pipeline](#pipeline)
- [Roadmap](#roadmap)
- [Consequences](#consequences)

## Decision and reason

Write down, in one file, the fixed sequence by which bytes received
over the wire become the pixels painted into the window. The sequence
itself is not a new decision — it is already how `src/` works, spread
across six files' worth of comments and function names — only putting
it in one place, as a numbered pipeline, is new.

## Context

Nothing in `src/` currently names this sequence as a single thing.
Each stage is documented, if at all, where it lives
([`createDOM`](../../../src/HTML/parser.c),
[`buildLayout`](../../../src/HTML/layout_tree.c),
[`renderLayout`](../../../src/renderer/page.c)), with no file
answering "what happens, in order, from a page load to a painted
frame" on its own. [`html_element.md`](../html_element/html_element.md),
[`entity_decoding.md`](../entity_decoding/entity_decoding.md) and
[`supported_markup.md`](../supported_markup/supported_markup.md) each
already document one stage, or one cross-cutting concern inside a
stage, in detail — this AADR is the map they all sit on.

## Architecture

### Current State

```mermaid
flowchart 
    W["1. Network fetch\nsrc/network/network.c"] --> T["2. Tokenize\ntokenizeHTML()"]
    T --> D["3. Build DOM\nbuildDOM() -> tab->DOM"]
    D --> ST["4. Apply styles\napplyStyles()/parseStyle()"]
    ST --> L["5. Build layout tree\nbuildLayout() -> tab->LAYOUT"]
    L --> F["6. Flow (box model)\nBFCLayout()"]
    F --> P["7. Paint\nrenderLayout()"]
    F -. "re-run alone on resize" .-> F
    P -. "re-run alone every frame" .-> P

    W -.- WN["Raw response bytes\n(char* source)"]
    T --- TN["ItemNode\nisText\nisClosing\ncontent\nnext"]
    T -.- TNN["Flat list of ItemNodes"]
    D --- DN["TagNode\nisText\nisClosing\nname\ncontent\ncontentStorage\ntype\nlayout\nstyle\nstyleContentNodes\nclasses\nattr_href\nattr_id\nattr_class\nattr_style\nattributes\nnext\nprev\nchild\nparent\nlastChild\ntext\nimagePixelWidth\nimagePixelHeight\nimageSurface\nimageTexture\nelement"]
    D -.- DSN["Tree of TagNode's (tab->DOM), each\nwith an HtmlElement tag; style:\nStyles filled in next, per node"]
    ST -.- DSN
    L --- LN["LayoutNode\nlayout\ntag\ntype\nlines\nlastLine\nnext\nprev\nparent\nchild\nlastChild\nnextAllocation"]
    L -.- LFN["Parallel tree of LayoutNode's\n(tab->LAYOUT), one per TagNode; text\nas Text/PositionedWord/LineNode;\nlayout: Layout (x, y, w, h) filled in next"]
    F -.- LFN
    P -.- PN["SDL surfaces/textures painted\nto the window -- no new tree"]

    classDef note fill:#222,stroke:#888,stroke-dasharray: 4 2,color:#ccc;
    class WN,TNN,DSN,LFN,PN note
    linkStyle default stroke-width:3px;
```

### Future State

```mermaid
flowchart 
    W["1. Network fetch\nsrc/network/network.c"] --> T["2. Tokenize\ntokenizeHTML()"]
    T --> D["3. Build DOM\nbuildDOM() -> tab->DOM"]
    D --> ST["4. Apply styles\napplyStyles()/parseStyle()"]
    ST --> L["5. Build layout tree\nbuildLayout() -> tab->LAYOUT"]
    L --> F["6. Flow (box model)\nBFCLayout()"]
    F --> P["7. Paint\nrenderLayout()"]
    F -. "re-run alone on resize" .-> F
    P -. "re-run alone every frame" .-> P

    W -.- WN["Raw response bytes\n(char* source)"]
    T --- TN["ItemNode\nisText\nisClosing\ncontent\nnext"]
    T -.- TNN["Flat list of ItemNodes"]
    D --- DN["TagNode\nisText\nisClosing\nname\ncontent\ncontentStorage\ntype\nlayout\nstyle\nstyleContentNodes\nclasses\nattr_href\nattr_id\nattr_class\nattr_style\nattributes\nnext\nprev\nchild\nparent\nlastChild\ntext\nimagePixelWidth\nimagePixelHeight\nimageSurface\nimageTexture\nelement"]
    D -.- DSN["Tree of TagNode's (tab->DOM), each\nwith an HtmlElement tag; style:\nStyles filled in next, per node"]
    ST -.- DSN
    L --- LN["LayoutNode\nlayout\ntag\ntype\nlines\nlastLine\nnext\nprev\nparent\nchild\nlastChild\nnextAllocation"]
    L -.- LFN["Parallel tree of LayoutNode's\n(tab->LAYOUT), one per TagNode; text\nas Text/PositionedWord/LineNode;\nlayout: Layout (x, y, w, h) filled in next"]
    F -.- LFN
    P -.- PN["SDL surfaces/textures painted\nto the window -- no new tree"]

    classDef note fill:#222,stroke:#888,stroke-dasharray: 4 2,color:#ccc;
    class WN,TNN,DSN,LFN,PN note
    linkStyle default stroke-width:3px;
```

### Pipeline

1. **Network fetch** — [`src/network/network.c`](../../../src/network/network.c)
   fetches the page, and any linked stylesheet, over the wire.
   - Runs on its own thread per tab; an `atomic_bool *cancelled` flag
     lets every later stage bail out early if the tab navigates away
     or closes mid-load.
2. **Tokenize** — `tokenizeHTML()`
   ([`src/HTML/tokenizer.c`](../../../src/HTML/tokenizer.c)) turns the
   raw HTML text into a flat list of `ItemNode` tokens: tag open, tag
   close, or text.
   - `<script>` content is the one raw-text special case
     (`isScript`): its body is captured as one token instead of being
     tokenized as nested tags.
3. **Build DOM** — `buildDOM()`
   ([`src/HTML/parser.c`](../../../src/HTML/parser.c)) turns the token
   list into the `TagNode` tree, `tab->DOM` — the browser's own
   in-memory DOM for that page.
   - Synthesizes `<html>`/`<head>`/`<body>` when the source has none
     (a page that starts straight with `<title>` or `<p>`); a page
     that already opens with `<!doctype>`/`<html>`/`<head>`/`<body>`
     is untouched.
   - Builds each node's `HtmlElement` tag here too
     (`htmlElementFromName()`, see
     [`html_element.md`](../html_element/html_element.md)), so every
     later stage switches on `element.enum_` instead of re-deriving
     the tag's kind from its name string.
   - `collectStylesheet()` gathers inline `<style>` text and fetched
     `<link rel="stylesheet">` content as it goes, ready for stage 4.
4. **Apply styles** — `applyStyles()`/`parseStyle()`
   ([`src/CSS/style.c`](../../../src/CSS/style.c)) walk the built DOM
   once, cascading inherited properties (font size, colour, ...) and
   per-tag-kind defaults into each node's own `style` field.
   - Reads the stylesheet text stage 3 already collected; nothing is
     fetched here.
5. **Build layout tree** — `buildLayout()`
   ([`src/HTML/layout_tree.c`](../../../src/HTML/layout_tree.c)) walks
   the now-styled DOM and builds a parallel tree, `tab->LAYOUT` — one
   `LayoutNode` per `TagNode` ([`layout.h`](../../../include/HTML/layout.h)),
   holding box geometry and, for text, line-broken words.
6. **Flow (box model)** — `BFCLayout()`
   ([`src/HTML/layout.c`](../../../src/HTML/layout.c)) fills in each
   `LayoutNode`'s real `x`/`y`/`w`/`h`.
   - Runs once right after stage 5, and again on its own — without
     rebuilding the `LayoutNode` tree — whenever the window resizes
     ([`src/browser/events.c`](../../../src/browser/events.c)'s resize
     handler).
7. **Paint** — `renderLayout()`
   ([`src/renderer/page.c`](../../../src/renderer/page.c)) walks
   `tab->LAYOUT` every frame and draws it.
   - Never touches `DOM`, never rebuilds `LAYOUT` — it only paints
     what stages 1 through 6 already produced.

## Roadmap

Purely descriptive: nothing here is staged work. Its purpose is as a
map for AADRs that refactor one stage at a time into C23 — each such
AADR ([`html_element.md`](../html_element/html_element.md) was the
first) should say which numbered stage(s) above it touches, instead of
re-describing the pipeline itself. Keep this file's step numbers and
file/function names in sync if a stage is ever split, merged, or
moved to a different file.

## Consequences

- A full page load re-runs every stage, 1 through 7, once.
- A window resize re-runs stage 6 alone, reusing the existing
  `LayoutNode` tree built in stage 5.
- Every other frame re-runs stage 7 alone: painting is never the
  trigger for re-tokenizing, rebuilding the DOM, re-styling, or
  re-laying-out.
- `tab->DOM` and `tab->LAYOUT` are separate trees that shadow each
  other one-to-one (`LayoutNode->tag` points back at its `TagNode`);
  neither is rebuilt from scratch except by a fresh stage-1 load.

---

(c) 2026 by dbj@dbj.org | MIT license
