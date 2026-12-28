---
version: 1.0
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
- "The same" means: Human is satisfied it is the same

<p align="center">
  <img src="reference_page_target.png" width="50%" alt="method.dbj.org">
</p>

## The Plan

Each step builds on the steps before it. The gaps listed come from comparing the reference page's HTML and CSS, as served on 2026-12-27, with `speculator` source.

"Pipeline stage" is the stage number defined in [the_pipeline.md](../../logic/the_pipeline/the_pipeline.md#stages): the top-level steps by which `speculator` produces pixels on screen, starting from bytes coming from a remote place "over a wire".

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| # | Step | Status | Pipeline stage | Notes |
|---|---|---|---|---|
| 1 | Load the page's resources as Firefox does | <b class="dbj_done"></b> | 1, 2 | `rel` is now read as a list of words, so `preload stylesheet` loads. Stylesheets inside `<noscript>`, and `alternate` ones, are skipped. `render_images = true` is set in `bin/speculator.ini`. |
| 2 | Complete selector matching | <b class="dbj_done"></b> | 3 | Design: [css_selectors.md](../css_selectors/css_selectors.md). Unsupported selectors are skipped. `@media` came later: [css_media.md](../css_media/css_media.md). |
| 3 | Correct the cascade | <b class="dbj_done"></b> | 3 | Specificity and `!important` work, see [css_selectors.md](../css_selectors/css_selectors.md#architecture). Repeated selectors and stylesheet order were fixed by step 2. |
| 4 | Custom properties and `calc()` | <b class="dbj_done"></b> | 3 | Design: [css_values.md](../css_values/css_values.md). The page now has its own text colours, background grey and padding. `min()`, `max()` and `clamp()` are not supported. |
| 5 | Missing properties and Firefox's default styles | <b class="dbj_done"></b> | 3 | Headings, paragraphs, lists, links and `body` start from Firefox's defaults. `::before` and `::after` text is generated from `content`. A unitless `line-height` and `em` lengths follow the element's own font size. Read and stored, but used only by step 12: `visibility`, `position`, `opacity`, `letter-spacing` and `text-decoration`. |
| 6 | Box sizing | <b class="dbj_done"></b> | 5 | `box-sizing`, `max-width`, `min-height` and centring by auto margins work, for flex boxes too. Percentages resolve against the parent box; a percentage height counts only when the parent has a set height. Not done: `max-height`, `min-width`, and borders, which still take no space (12). |
| 7 | Text in the right font and weight | <b class="dbj_done"></b> | 5, 6 | Decided: Ubuntu is bundled in `assets/Ubuntu`, so the page looks the same on every machine. The first bundled font named in `font-family` is used, otherwise Poppins. Weights are drawn as regular, medium or bold. Word widths match the Firefox screenshot. Font sizes are rounded to whole pixels. |
| 8 | Inline layout | <b class="dbj_done"></b> | 4, 5 | Words, images, icons, buttons and `inline-block` / `inline-flex` boxes share one line and one baseline. Lines follow `line-height`, spaces have the font's own width, white space collapses, `&nbsp;` and `<br>` work. Links inside text can be hovered and clicked. Not done: `vertical-align`, `white-space`, breaking a long word, and the padding and background of inline elements such as `code`. |
| 9 | Header: flex layout | <b class="dbj_done"></b> | 4, 5 | `justify-content`, `align-items`, auto margins, wrapping and `flex` (grow, shrink, basis) work, and items keep their content width. Text directly in a flex box is an item. svg, canvas and the like keep their own size and proportions. The header has the logo block, theme button and right-hand menu in place. Not done: `align-self`, `align-content`, `order`, reversed directions, wrapping columns, and baseline alignment. A shrinking item can become narrower than its longest word. |
| 10 | Images and icons | <b class="dbj_done"></b> | 3, 5, 6 | The `width` and `height` attributes of `img` and `svg` count as styles that any rule overrides. The grey frame is drawn only for something that is not going to be shown. An svg is drawn when first painted, at its real size, with `currentColor` as the text colour. Not done: `fill` and `stroke` set by a stylesheet. |
| 11 | `details` and `summary` | <b class="dbj_done"></b> | 4, 6 | Closed by default: only the summary shows, with its triangle, sized and placed as in Firefox. With the `open` attribute everything shows and the triangle points down. `list-style: none`, or a `display` other than `list-item`, removes the triangle. This is uid 31 in [supported_markup.md](../supported_markup/supported_markup.md). A click on the summary opens or closes it. Not done: rules for `details[open]` do not follow a click, bullets in the lists inside, and the "Details" label Firefox gives a `details` without a `summary`. |
| 12 | Remaining painting | <b class="dbj_done"></b> | 6 | Borders have their own width and colour, and take up space. The background of `html`, or else `body`, covers the whole page area. Underlines, opacity, letter spacing, hidden elements and font sizes such as 11.2px are drawn. A hidden element with `position: fixed` or `absolute` takes no space. Not done: placing positioned elements that can be seen, dashed and dotted borders (drawn solid), rounded corners, gaps in an underline around letters that reach below it, and an element's opacity applied to it as a whole: overlapping parts of it show through each other. |
| 13 | Compare, fix what is left, and record the result | <b class="dbj_done"></b> | n/a | DBJ compared the page by eye on 2026-12-28 and accepted it. Fixed on the way: links that did nothing when clicked. Lines of text are up to 3 pixels wider or narrower than in Firefox. The screenshot was taken in a window 1099 pixels high: in a taller one the footer sits lower, in Firefox too. |

Not needed for this target: JavaScript, the dark theme, hover effects, transitions, and list markers, since every list on the page is either unmarked or inside a closed `details`.
