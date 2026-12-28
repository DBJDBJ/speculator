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
uid: 2026-12-28-css-media
---

# CSS @media

- [Decision and reason](#decision-and-reason)
- [Context](#context)
- [Architecture](#architecture)
- [Options weighed](#options-weighed)
- [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

Rules inside an `@media` block are kept, each with the condition of its block. A rule is used only while its condition holds. When the window is resized and a condition changes, the open page gets its styles and layout again, without being fetched again. This is how pages adapt to the width of the window.

**What a condition can test**

| Test | Answer |
|---|---|
| `min-width`, `max-width`, `min-height`, `max-height` | compared with the window, in `px`, `em` or `rem` (1em is 16px) |
| `screen`, `all`, `only screen` | yes |
| `print` | no |
| `prefers-color-scheme` | `light` |
| `prefers-reduced-motion` | `no-preference` |
| `hover`, `any-hover` | `hover` |
| `pointer`, `any-pointer` | `fine` |

Tests are joined by `and`; a comma means "or"; `not` in front of a query turns it round.

- The width is that of the whole window, scrollbar included, as in Firefox. The height is that of the page area, without Speculator's own bars.
- `@media` inside `@media` works: both conditions must hold.
- The `media` attribute of `<link>` and `<style>` is read the same way. Today it is ignored, so a page's print stylesheet is applied to the screen.
- **Not supported:** any other test, `or`, and ranges such as `(width >= 600px)`. A query with one of these never holds, not even with `not` in front. The other queries in its list still count.
- Other `@` blocks, such as `@supports` and `@layer`, are still skipped whole.

A rule's condition does not make it stronger: specificity and page order decide, as before.

## Context

Before this, every `@media` block was skipped, by the [selector design](../css_selectors/css_selectors.md#decision-and-reason). Measured on 2026-12-28:

| Page | `@media` blocks | What they test |
|---|---|---|
| bbc.com | 346 | 344 a largest width, from 399 to 8192 pixels; 2 `hover` |
| Iceberg, stylesheet and page | 8 | 6 a largest width, from 340 to 900 pixels; the dark theme; reduced motion |
| [Reference page](../reference_page_target/reference_page_target.md) | 8 | 7 a largest width, from 340 to 900 pixels; reduced motion |

At Speculator's starting width, 1200 pixels, 40 of bbc.com's blocks hold: the 38 that test for 1279 or 8192 pixels, and the 2 for `hover`. None hold on the other two pages; theirs are for narrower windows.

This is in stage 3 of [the pipeline](../../logic/the_pipeline/the_pipeline.md#stages), apply styles. New is that stages 3 to 5 can run again for a page that is already open.

## Architecture

![Parsing a stylesheet gives a list of rules, each with its condition, if it has one. A condition is made of tests, a tagged union: the window's size, or an answer that is always yes or always no. The window size decides which conditions hold. Rules whose condition holds are matched to the elements, which gives the layout tree. Resizing goes the same way again, but only when a condition changed.](css_media.drawio.png)

Diagram source: [css_media.drawio](css_media.drawio)

A test is a tagged union of two kinds. One compares the window's width or height with a number of pixels. The other is an answer already known when the stylesheet is read, because nothing changes it while Speculator runs.

Every condition remembers whether it held when the page was last styled. Before a page is drawn, its window size is compared with the present one. If that differs the conditions are worked out again, and if none changed the page is only laid out again, as before. This also covers pages in other tabs, and pages that were still loading during the resize.

Styling a page again starts from its DOM tree. Matched rules, custom properties, `::before` and `::after` are made anew. Pictures, opened sections, and the scroll position are kept. So are the drawn words, unless their font, size, weight, colour or letter spacing changed: drawing them all again took most of the time.

## Options weighed

| | How it works | For and against |
|---|---|---|
| **A (chosen)** | Rules keep their condition, and the page is styled again when one changes | Resizing works as in Firefox, at the cost of a way to style an open page again |
| B | Conditions are checked once, when the page loads | Less code. After a resize the page keeps the styles of the old width until it is reloaded |
| C | Stylesheets are parsed again at every change | No condition to keep with a rule, but the same styling again as A, and more work at each resize |

## Consequences

- bbc.com gets the margins and gaps meant for its width. Its columns change only in part at 1200 pixels: 10 of the 45 column lists it sets inside `@media` are in blocks that hold there. The other 35 are for narrower windows.
- Some of what bbc.com sets there still has no effect, such as `max-width: min(...)`, which Speculator does not read.
- Iceberg shows two articles to a row at 900 pixels or less, and one at 600 or less.
- The reference page looks the same at 1200 pixels, and adapts below 900.
- A resize that crosses one of a page's widths takes longer than one that does not, since every rule is matched again. Measured in the debug build: about 0.4 seconds for bbc.com, against 0.08 for a plain resize, and 0.05 seconds for Iceberg.
- The dark theme is never chosen: Speculator always answers `light`.

---

(c) 2026 by dbj@dbj.org | MIT license
