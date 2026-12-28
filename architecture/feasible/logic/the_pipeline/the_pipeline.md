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
status: done
uid: 2026-12-27-the-pipeline
---

Caveat Emptor: by done in here we mean: Logical architecture is decided and presented. Various other AADR's are , and will be, implementation of this LADR.

# The Pipeline

- [The pipeline](#the-pipeline)
  - [What is described, architected and decided](#what-is-described-architected-and-decided)
  - [Logical Architecture](#logical-architecture)
    - [Stages](#stages)
    - [Rules](#rules)
  - [Implementations](#implementations)


## What is described, architected and decided

The pipeline in this context is the fixed sequence of six stages by which `speculator` browser turns bytes received over the wire into pixels in the window. This is the browser's main job.

This is the top-level logical architecture. It describes what each pipeline stage does and what it hands to the next, not how the code does it. Implementations change over time; the stages, their order and their numbers stay.

This file is the only place the pipeline is defined. Other documents link here and refer to stages by number.

## Logical Architecture

**The term "Logical Architecture" is defined in [DBJ Taxonomy](https://method.dbj.org/taxonomy/taxonomy_explained.html).**

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

![Six stages run in order: network fetch, parse, apply styles, build layout tree, flow, paint. Network fetch creates the raw bytes. Parse creates the DOM tree and apply styles fills in its styles. Build layout tree creates the layout tree and flow fills in positions and sizes. Paint draws the window pixels. Flow runs again on its own on window resize, and paint on every frame.](the_pipeline.drawio.png)

Diagram source: [the_pipeline.drawio](the_pipeline.drawio)

### Stages

| # | Stage | Takes | Produces |
|---|---|---|---|
| 1 | Network fetch | a URL | raw bytes of the page and of the resources it links to |
| 2 | Parse | page bytes | the DOM tree |
| 3 | Apply styles | DOM tree, stylesheets | the same DOM tree, with every node's style filled in |
| 4 | Build layout tree | styled DOM tree | the layout tree: the boxes to be laid out, without positions |
| 5 | Flow (box model) | layout tree, window size | the same layout tree, with every box's position and size filled in |
| 6 | Paint | positioned layout tree | pixels in the window |

### Rules

- On a page load, the stages run in order, 1 to 6.
- Linked resources, such as stylesheets and pictures, are found only once the page is parsed. Stage 1 fetches the stylesheets then, before stage 3 starts.
- Pictures are fetched after the page is first painted, see [pictures_after_page.md](../../application/pictures_after_page/pictures_after_page.md).
- Flow runs again on its own when the window is resized or pictures arrive. Stages 1 to 4 do not.
- Paint runs again on its own every frame. It changes neither the DOM tree nor the layout tree's geometry.
- A failure to fetch or parse becomes a small error page, which goes through this same pipeline. There is no separate path for showing errors.
- A page load can be cancelled part-way, when its tab navigates away or closes.

## Implementations

| Implementation | Status | Described in |
|---|---|---|
| Separate tokenizer, then DOM build | replaced 2026-12-27 | [wire_to_pixels.md, Previous State](../../application/to_dom_direct/wire_to_pixels/wire_to_pixels.md#previous-state) |
| Parser builds the DOM tree directly | current | [wire_to_pixels.md](../../application/to_dom_direct/wire_to_pixels/wire_to_pixels.md) |
| Changes needed to render the reference page as Firefox does | current | [reference_page_target.md](../../application/reference_page_target/reference_page_target.md) |

---

(c) 2026 by dbj@dbj.org | MIT license
