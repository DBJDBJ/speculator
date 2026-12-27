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
status: doing
uid: 2026-12-27-reference-page-target
---

# Reference page target

- [Reference page target](#reference-page-target)
  - [The Requirement](#the-requirement)
  - [The Plan](#the-plan)

## The Requirement

Requirement: `speculator` browser, to render the reference page the same as Firefox does.

- Reference page: https://method.dbj.org/
- Reference browser: Firefox, latest release as of 2026-12-27, which is 162.0.2
- Reference rendering: the screenshot below, 1280 x 1109 pixels

<p align="center">
  <img src="reference_page_target.png" width="50%" alt="method.dbj.org">
</p>

## The Plan

Each step builds on the steps before it. The gaps listed come from comparing the reference page's HTML and CSS, as served on 2026-12-27, with `speculator` source.

"Pipeline stage" is the stage number defined in [the_pipeline.md](../the_pipeline/the_pipeline.md#stages): the top-level steps by which `speculator` produces pixels on screen, starting from bytes coming from a remote place "over a wire".

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| # | Step | Status | Pipeline stage | Notes |
|---|---|---|---|---|
| 1 | Fix the reference: save a local copy of the page (HTML, stylesheet, two images), and retake the screenshot from it in Firefox 162.0.2 | <b class="dbj_tbd"></b> | n/a | The live page can change at any time. The Firefox installed here on 2026-12-27 was 161.0, and the current screenshot does not record its version. Record version, viewport and scale beside the new one. |
| 2 | Make the comparison repeatable: render the local copy at the same viewport, save the page area without speculator's own bars, and diff it against the reference | <b class="dbj_tbd"></b> | 6 | Also agree here what counts as "the same". Suggested: box positions within 1 px, text judged by eye, because the two browsers smooth glyph edges differently. |
| 3 | Load the page's resources as Firefox does | <b class="dbj_tbd"></b> | 1, 2 | The main stylesheet is skipped today: its `rel` is `preload stylesheet`, and only an exact `stylesheet` matches. A `<style>` inside `<noscript>` must be ignored, or it hides the theme button. Images and svg need `render_images = true`. |
| 4 | Complete selector matching | <b class="dbj_tbd"></b> | 3 | Needed: `*`, `:root`, `[data-theme=light]`, `>`, compound selectors, `:first-child`, `:last-child`, `::after`. Unsupported selectors and non-matching `@media` blocks must be skipped cleanly. |
| 5 | Correct the cascade | <b class="dbj_tbd"></b> | 3 | A repeated selector currently replaces the earlier rule instead of adding to it (`.footer`, `:root`). Add specificity, source order and `!important`. |
| 6 | Custom properties and `calc()` | <b class="dbj_tbd"></b> | 3 | Nearly every colour and size on the page goes through `var(--...)`. The page's own `--main-width: 1200px` must override the theme's 720px. |
| 7 | Missing properties and Firefox's default styles | <b class="dbj_tbd"></b> | 3 | Properties: `background-color`, `column-gap`, `min-height`, `justify-content`, `inline-flex`, `visibility`, `position`, `opacity`, `letter-spacing`, `text-decoration`. A unitless `line-height: 1.6` is read as 1.6 px. Heading, list and link defaults differ from Firefox's. |
| 8 | Box sizing | <b class="dbj_tbd"></b> | 5 | `box-sizing: border-box`, `max-width`, `min-height`, and centring by `margin: auto`. `max-width` is parsed today but layout never reads it. Percentages must resolve against the parent box, not the window. |
| 9 | Text in the right font and weight | <b class="dbj_tbd"></b> | 5, 6 | Firefox picks Ubuntu from the page's font list; speculator always uses Poppins. The installed Ubuntu font opens through SDL_ttf at regular, medium and bold. Decide: use the system's copy, or bundle it in `assets/`. |
| 10 | Inline layout | <b class="dbj_tbd"></b> | 5 | Use `line-height` for line boxes, align mixed sizes on the baseline, use the font's real space width instead of a fixed 8 px, keep `&nbsp;`, and place the small svg icons within the line. |
| 11 | Header: flex layout | <b class="dbj_tbd"></b> | 5 | `justify-content: space-between`, `align-items`, wrapping, and items kept at their content width instead of stretched. Gives the logo block, theme button and right-hand menu. |
| 12 | Images and icons | <b class="dbj_tbd"></b> | 5, 6 | Keep aspect ratio (the logo has only `height=30`), apply `max-width: 100%`, and drop the placeholder border and background once an image is loaded. `currentColor` in svg is drawn grey today and must take the text colour. |
| 13 | `details` and `summary` | <b class="dbj_tbd"></b> | 4, 6 | Closed by default: only the summary shows, with its triangle. This is uid 31 in [supported_markup.md](../supported_markup/supported_markup.md). Opening on click is not needed for this target. |
| 14 | Remaining painting | <b class="dbj_tbd"></b> | 6 | Page background from `body` over the whole canvas, footer link underlines, the tagline's opacity, and the hidden "go to top" link taking no space. |
| 15 | Compare, fix what is left, and record the result | <b class="dbj_tbd"></b> | n/a | Run the comparison from step 2, and check the bundled pages for regressions. Update [supported_markup.md](../supported_markup/supported_markup.md), then set this record to done. |

Not needed for this target: JavaScript, the dark theme, hover effects, transitions, and list markers, since every list on the page is either unmarked or inside a closed `details`.
