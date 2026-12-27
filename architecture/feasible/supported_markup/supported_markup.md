---
version: 1.2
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
uid: 2026-12-25-supported-markup
---

<h1> Supported HTML tags</h1>

- [Decision and reason](#decision-and-reason)
- [Tag table](#tag-table)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

One table, in this file, is the record of HTML speculator supports, and to what extent.

Reference page: see [reference_page_target.md](../reference_page_target/reference_page_target.md).

## Tag table

Status column uses the shared markup and colours from [dbj_statuses.md](../../dbj_statuses.md): `yes` → done, `no` → tbd, `partial` → doing.

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | tag | status | comment |
|---|---|---|---|
| 1 | html | <b class="dbj_done"></b> | generic block container; recognized as the document root when reconstructing a full document for the Ctrl+Shift+C HTML-copy feature |
| 2 | head | <b class="dbj_done"></b> | hidden from layout; its `style`/`link` children are collected as stylesheets |
| 3 | body | <b class="dbj_done"></b> | generic block container, no special case needed |
| 4 | title | <b class="dbj_done"></b> | read once to set the tab's own title; never rendered inside the page |
| 5 | meta | <b class="dbj_tbd"></b> | parsed as a void tag only; charset/viewport are not read |
| 6 | link | <b class="dbj_done"></b> | `rel="stylesheet"` is fetched and applied; any other `rel` is ignored |
| 7 | style | <b class="dbj_done"></b> | inline stylesheet, hidden from layout |
| 8 | script | <b class="dbj_doing"></b> | hidden from layout; content parsing is switched off by default, on when `script_content_parsing = true` in the ini file -- parsed content is never executed |
| 9 | div | <b class="dbj_done"></b> | generic block container |
| 10 | p | <b class="dbj_done"></b> | 1em top/bottom margin by default |
| 11 | span | <b class="dbj_done"></b> | inline |
| 12 | a | <b class="dbj_done"></b> | inline; with an `href` it is blue by default and a click navigates; the default underline is stored but not drawn yet |
| 13 | b, strong | <b class="dbj_done"></b> | bold (weight 700), inline |
| 14 | i, em | <b class="dbj_doing"></b> | inline only; no italic is applied -- there is no `font-style` property yet |
| 15 | u | <b class="dbj_doing"></b> | inline only; `text-decoration` is read and stored, but no underline is drawn yet |
| 16 | h1..h6 | <b class="dbj_done"></b> | Firefox's default size and margins for each level, all bold |
| 17 | br | <b class="dbj_done"></b> | ends the line; on a line of its own it leaves one empty line |
| 18 | hr | <b class="dbj_done"></b> | void block box: 1px background-coloured rule, 8px top/bottom margin |
| 19 | ul, ol | <b class="dbj_doing"></b> | 1em top/bottom margin (none when nested) and 40px left padding by default; no bullets or numbers |
| 20 | li | <b class="dbj_doing"></b> | generic block; no marker glyph |
| 21 | table, td, th | <b class="dbj_tbd"></b> | generic blocks; no grid/cell layout |
| 22 | tr | <b class="dbj_doing"></b> | flex-row display only, outside any real table layout |
| 23 | img | <b class="dbj_doing"></b> | void tag; off by default, on when `render_images = true` in the ini file its `src` is fetched, decoded, and painted into the box, sized to its real pixel dimensions instead of the generic 300x150 default; when CSS sets only one side, or `max-width` limits it, the proportions are kept -- its `width`/`height` attributes are not read yet, no `object-fit`-style cropping |
| 24 | button | <b class="dbj_doing"></b> | laid out in the line as a box of its own, with border, padding and background; not an interactive control |
| 25 | input, select, textarea, label, form | <b class="dbj_doing"></b> | `input`/`select`/`textarea` styled as a bordered, padded inline box like `button`; `label` is inline; `form` is a generic block (same as `div`) -- none is an interactive control, no focus/typing/dropdown |
| 26 | pre, code, blockquote | <b class="dbj_doing"></b> | `blockquote` gets a left border, indent and muted colour; `pre` gets a padded, bordered background box; `code` is an inline padded background span -- all three still wrap and reflow like normal text: no monospace font (none is bundled in `assets/`) and no literal whitespace preservation (inline layout collapses every run of spaces, tabs and newlines); `code`'s own padding and background are not drawn |
| 27 | small | <b class="dbj_done"></b> | inline, font-size scaled to 0.83x the parent's computed size |
| 28 | nav, header, footer, main, section, article, aside | <b class="dbj_done"></b> | generic block container, same baseline as `div` -- no extra semantics needed for that |
| 29 | svg | <b class="dbj_doing"></b> | box is sized to the element's own `width`/`height` attributes (its real intrinsic size), falling back to the generic 300x150 replaced-element default when either is missing; off by default, on when `render_images = true` in the ini file its own markup (not a fetch -- it's already inline) is rasterized by SDL_image's bundled SVG decoder and painted into that box |
| 30 | canvas, iframe, video, audio | <b class="dbj_doing"></b> | no embedded-content rendering of any kind -- `canvas`'s own `width`/`height` attributes still size its box (uid 29's reasoning), `iframe`/`video`/`audio` just show the generic 300x150 bounding box; unlike `img`/`svg`, `render_images = true` changes nothing here -- `canvas` has no markup or fetchable content to decode, only a scripting API nothing here executes, and the other three are out of scope for now regardless |
| 31 | details, summary | <b class="dbj_doing"></b> | generic block container, same baseline as `div` -- no extra semantics needed, same reasoning as uid 28; no disclosure triangle yet, unlike `li`'s marker glyph (uid 20) this one is still to be implemented, not out of scope |

HTML entity decoding (`&amp;`, `&#NNN;`, ...) is tracked separately in [entity_decoding.md](../entity_decoding/entity_decoding.md), since it isn't a tag.


---

(c) 2026 by dbj@dbj.org | MIT license
