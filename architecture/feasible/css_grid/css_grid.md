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
status: doing
uid: 2026-12-28-css-grid
---

# CSS Grid

- [Decision and reason](#decision-and-reason)
- [Context](#context)
- [Architecture](#architecture)
- [Options weighed](#options-weighed)
- [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

`display: grid` and `inline-grid` get their own layout, beside block and flex layout. It covers the part of CSS Grid that Iceberg and bbc.com use, not the whole specification.

**What is supported**

| Property | Values |
|---|---|
| `grid-template-columns`, `grid-template-rows` | a list of sizes, with `repeat(number, ...)` |
| `grid-auto-columns`, `grid-auto-rows` | the same, for columns and rows that no template names |
| `grid-column`, `grid-row`, and their `-start` and `-end` | a line number, `span number`, or `auto` |
| `grid-auto-flow` | `row`, `column` |
| `gap`, `justify-content`, `align-items` | as in flex layout |
| `justify-items`, `justify-self`, `align-self`, `place-items` | `start`, `center`, `end`, `stretch` |

**A size** is a length or percentage, a share of the space left (`1fr`), or the content's own size (`auto`, `min-content`, `max-content`). `minmax(a, b)` gives a smallest and a largest one.

**Placing items:** items with a given row and column go there first, then those with a given row. The others follow in page order, each in the next free place. Rows are added as they are needed.

**Column widths:** fixed sizes first, then columns sized by their content. The `fr` columns share what is left. If there are none, `auto` columns grow to fill the box.

**Row heights:** as tall as the tallest item in the row, laid out at its final width. `fr` rows share the height only when the box has a height of its own; otherwise they are sized by their content.

**What is not supported** makes its declaration be ignored, as for any other property: named lines and areas, `auto-fill` and `auto-fit`, `subgrid`, `dense`, and negative line numbers.

## Context

Without grid layout, the children of a grid box are stacked in one column. Measured on 2026-12-28:

- **Iceberg** has two kinds of grid: the pinned article, one column (`1fr`), and the articles below it, three (`repeat(3, 1fr)`).
- **bbc.com** says `display: grid` 77 times. Most of these have equal columns, from 1 to 24 of them, with items that span several: `grid-column: 1/span 12`.

This is in stages 3 to 5 of [the pipeline](../the_pipeline/the_pipeline.md#stages): styles are read in 3, a grid box's children become its items in 4, and the grid itself is laid out in 5.

## Architecture

![Items are the children of the grid box, in page order. Step 1 places them, giving each its columns and rows. Step 2 shares out the width over the columns. Step 3 lays out each item at that width, which gives the row heights. Step 4 aligns every item inside its own area. Steps 2 and 3 use the track size, a tagged union: a length, a share, or the content's size.](css_grid.drawio.png)

Diagram source: [css_grid.drawio](css_grid.drawio)

Columns are settled before rows because a text's height depends on its width, not the other way round.

Measuring an item and laying it out at a given size is the same work as in flex layout, and is shared with it. That includes remembering the results, which keeps grids inside grids fast.

Few elements are grids, so a list of sizes is stored once for each element that has one, not in every element's style.

## Options weighed

| | How it works | For and against |
|---|---|---|
| **A (chosen)** | Own layout for the subset above | Covers both pages, and what is left out can be added later |
| B | Treat a grid as a wrapping flex box | Little code. Works for Iceberg, but not for items that span columns or stand in a given place, which bbc.com relies on |
| C | The whole specification | Much more code, for features neither page uses |

## Consequences

- Iceberg shows its articles three to a row.
- bbc.com improves only in part. It sets 45 of its 63 column lists inside `@media` blocks, and those are [skipped](../css_selectors/css_selectors.md#decision-and-reason). Reading `@media` is a step of its own, and the next one for that page.
- Iceberg's pictures keep their own proportions, so the cards in a row differ in what fills them. Firefox crops them all to 16:9, which takes `aspect-ratio`, `object-fit` and placing by `position: absolute`. None of these are supported yet.
- In Firefox an `fr` column is never narrower than its longest word. Here it can be, and the word then sticks out.
- A list holds at most 200 sizes; a longer one is ignored. Line numbers and spans above 1000 count as 1000.
- An item that spans several content-sized columns or rows and needs more room than they have gives all of the extra to the last of them. Firefox spreads it.

---

(c) 2026 by dbj@dbj.org | MIT license
