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
uid: 2026-12-27-css-selectors
---

# CSS selector matching

- [Decision and reason](#decision-and-reason)
- [Context](#context)
- [Architecture](#architecture)
- [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

Replace the tree of selector names with a flat list of rules, in page order. Each rule has one selector, parsed once into tagged-union parts, and its declarations.

A selector is a row of parts. The part kinds are:

| Part | Example |
|---|---|
| any element | `*` |
| tag | `h2` |
| class | `.menu` |
| id | `#top` |
| attribute, present or equal | `[open]`, `[data-theme=light]` |
| root element | `:root` |
| first child, last child | `:first-child`, `:last-child` |

Each part also says how it joins the one before it: same element (`.top-link.hidden`), child (`>`), or descendant (a space).

A selector may end in `::before` or `::after`. Its rule is then stored for that pseudo-element, not for the element itself.

What is not supported is dropped, never guessed:

- A selector with any other part, such as `:hover` or `:not()`, is dropped. The other selectors in the same comma-separated list still apply.
- Every `@` block is skipped whole, except `@media`: [css_media.md](../css_media/css_media.md).

This is all the reference page needs. Its remaining selectors are for states it is not in, such as hover or the dark theme, and none of its `@media` conditions hold at the reference width.

## Context

This is step 2 of the [reference page plan](../reference_page_target/reference_page_target.md#the-plan), in stage 3 of [the pipeline](../../logic/the_pipeline/the_pipeline.md#stages).

Today a selector is split on spaces and each piece is compared as one name. So `.logo a` works, but `.logo-switches>*`, `:root` and `[data-theme=light] .sun` can never match. The tree also merges rules with the same selector, and the later one wipes out the earlier.

Adding the new kinds to that tree was the alternative. It would keep the merging problem, and lose the page order that step 3 needs.

## Architecture

![Stylesheet text is parsed into a list of rules in page order. Each rule has a selector, made of tagged-union parts, and its declarations. Matching compares each rule with each element of the DOM tree and stores the matched rules on the element, separately for the element, its ::before and its ::after.](css_selectors.drawio.png)

Diagram source: [css_selectors.drawio](css_selectors.drawio)

- **Parse** turns stylesheet text into rules. Names stay slices of that text; nothing is copied.
- **Match** compares every rule with every element. It reads a selector from its last part back to its first, because the last part names the element being styled.
- **Order** decides which rule wins. Each rule has a specificity: ids count most, then classes, attributes and `:` parts, then tags. An element's matched rules are kept weakest first; equals stay in page order. They are applied in two passes, each ending with the element's own `style` attribute: first the normal declarations, then the `!important` ones.

## Consequences

- Repeated selectors, such as `.footer`, and stylesheet order come out right as a side effect.
- `::before` and `::after` become generated elements in the DOM tree, as first and last child, when their rules give a `content` text. "Copy HTML" leaves them out.
- `@media` blocks were left out of this step. They came later, with [css_media.md](../css_media/css_media.md).
- Every rule is tried on every element. That is simple, and took 0.24 s for bbc.com on 2026-12-27 (566 rules, 2863 elements, debug build), on the page-loading thread. If that becomes a problem, rules can be grouped by their last part later, without changing this design.

---

(c) 2026 by dbj@dbj.org | MIT license
