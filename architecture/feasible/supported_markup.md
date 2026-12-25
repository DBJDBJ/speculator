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
uid: 2026-12-25-supported-markup
---

# Supported HTML tags

- [Supported HTML tags](#supported-html-tags)
  - [Decision and reason](#decision-and-reason)
    - [Reference page](#reference-page)
  - [Context](#context)
  - [Tag table](#tag-table)
  - [Consequences](#consequences)
  - [Roadmap](#roadmap)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

One table, in this file, is the record of which HTML tags the renderer gives some meaning to and which it only parses without acting on. A tag not yet in the table has not been checked against the source and carries no claim either way -- add a row for it before relying on it.

### Reference page

https://method.dbj.org/

![method.dbj.org](supported_markup.png)

## Context

The parser itself is tag-name agnostic: anything that looks like an element becomes a
`TagNode`, styled and laid out the same generic way, whether the renderer gives that name
any meaning or not. A handful of names get looked up explicitly -- a default
style in `src/CSS/style.c`, a layout rule in `src/HTML/layout.c`, or a structural role in
`src/HTML/parser.c`/`serialize.c` -- the rest fall through to a plain block container with
styles inherited from its parent. That fallthrough is not a bug: a `<section>` or `<div>`
with no special case still renders as an ordinary box, exactly the table's "generic block"
comment below. "no" means the tag's usual browser behaviour (an image decoded, a list
numbered, a form field editable) does not happen here, not that the tag breaks the page.

## Tag table

| uid | tag | supported | comment |
|---|---|---|---|
| 1 | html | yes | generic block container; recognized as the document root when reconstructing a full document for the Ctrl+Shift+C HTML-copy feature |
| 2 | head | yes | hidden from layout; its `style`/`link` children are collected as stylesheets |
| 3 | body | yes | generic block container, no special case needed |
| 4 | title | yes | read once to set the tab's own title; never rendered inside the page |
| 5 | meta | no | parsed as a void tag only; charset/viewport are not read |
| 6 | link | yes | `rel="stylesheet"` is fetched and applied; any other `rel` is ignored |
| 7 | style | yes | inline stylesheet, hidden from layout |
| 8 | script | no | hidden from layout; content is parsed but never executed |
| 9 | div | yes | generic block container |
| 10 | p | yes | 16px top/bottom margin by default |
| 11 | span | yes | inline |
| 12 | a | yes | inline, blue by default, click navigates via its `href` |
| 13 | b, strong | yes | bold (weight 700), inline |
| 14 | i, em | partial | inline only; no italic is applied -- there is no `font-style` property yet |
| 15 | u | partial | inline only; no underline is drawn -- there is no `text-decoration` property yet |
| 16 | h1..h6 | yes | font-size and font-weight scale by level |
| 17 | br | yes | forces a line break in block layout |
| 18 | hr | no | void tag only; no rule line is drawn |
| 19 | ul, ol | partial | children render as generic blocks; no bullets or numbers |
| 20 | li | partial | top/bottom/left padding only; no marker glyph |
| 21 | table, td, th | no | generic blocks; no grid/cell layout |
| 22 | tr | partial | flex-row display only, outside any real table layout |
| 23 | img | no | void tag; no image fetch or decode |
| 24 | button | partial | border/padding/background styled; not an interactive control |
| 25 | input, select, textarea, label, form | no | no form-control rendering or interactivity |
| 26 | pre, code, blockquote | no | no special case: renders as a plain block, no monospace font, no whitespace preservation, no indent |
| 27 | small | no | no special case: defaults to block, not inline, and not a smaller font |
| 28 | nav, header, footer, main, section, article, aside | yes | generic block container, same baseline as `div` -- no extra semantics needed for that |
| 29 | svg, canvas, iframe, video, audio | no | no embedded-content rendering of any kind |

## Consequences

- A page that leans on an unsupported tag's native behaviour (list markers, table grid,
  form controls, `<img>`) still parses and still renders its text content, just without
  that behaviour -- it degrades, it does not fail. The table above tags this in advance;
  without it, each gap is only found by noticing a page look wrong.
- "partial" rows are the ones most likely to surprise someone reading the page's markup and
  expecting ordinary browser output (a bulleted `<li>`, an underlined `<a>`): worth a second
  look before assuming the engine, not the markup, is at fault.

## Roadmap

Not an audit done once: add a row (or correct one) whenever a tag's actual behaviour is
checked against the source, the same way this table's first pass was built -- by reading
`src/CSS/style.c`'s default-style cases, `include/HTML/utils.h`'s void-tag list, and
`src/HTML/layout.c`'s per-tag layout rules, not by assuming from the tag's usual browser
meaning.

---

(c) 2026 by dbj@dbj.org | MIT license
