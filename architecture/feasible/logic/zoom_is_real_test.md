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
uid: 2027-01-02-zoom-is-real-test
---

Caveat Emptor: by `tbd` in here we mean: what stands in the way of zoom is found and written down. How to remove it is not decided.

# Zoom is the real test

- [Zoom is the real test](#zoom-is-the-real-test)
  - [Why zoom](#why-zoom)
  - [What is still mixed](#what-is-still-mixed)
  - [What is already right](#what-is-already-right)
  - [What decides the speed](#what-decides-the-speed)
  - [What zoom does not prove](#what-zoom-does-not-prove)
  - [Basis](#basis)

## Why zoom

The big job left is to make DOM → layout → rendering work good and fast. Being able to introduce zoom in/out will be the sign that all is well.

Zoom is a good acceptance test because it fails wherever layout and rendering are still mixed. The split of the layout node into `topology` and `geometry` is what makes it feasible: topology normally stays, and only geometry is recomputed.

## What is still mixed

| | Where | What is mixed | What zoom needs |
|---|---|---|---|
| 1 | layout and painting everywhere | one CSS pixel = one screen pixel, and layout reads `WINDOW_W` / `WINDOW_H` directly | page size and screen size as two separate things, one factor between them |
| 2 | `text_word`, `parse_text()` | a word is measured by drawing it: its width comes from the bitmap | measuring without drawing |
| 3 | `render_layout()`, `render_borders()`, `render_underlines()` | painting still computes from CSS (borders, underlines, insets) and finds the hovered link | painting that only reads finished geometry |
| 4 | `render_page()` calls `page->fit()` | layout runs inside drawing (item 2.2 of the [ordering list](../CATEGORIZATION_AND_ORDERING.md)) | layout finished before drawing starts |

## What is already right

`fit_page()` is already the right single entry point. It re-evaluates `@media`, then either recomputes geometry or restyles. Zoom is the same event as a resize: the page just gets a different width.

## What decides the speed

Row 2 matters most. `load_text()` opens the font file again for every text node and draws every word of the page, visible or not. Each zoom step would repeat that for the whole page. This has not been measured: time it before changing anything.

## What zoom does not prove

Tables, floats and `position` can all be wrong and still zoom perfectly. Zoom shows that the pipeline is sound, not that the layout is complete. What is missing in the layout is listed in [Layout engine options](layout_engine_options.md#what-is-missing-in-our-layout).

## Basis

Branch `develop` at `9d6157b`, 2027-01-02. The code was read, not built or run.

---

(c) 2027 by Claude &amp; dbj@dbj.org | MIT license
