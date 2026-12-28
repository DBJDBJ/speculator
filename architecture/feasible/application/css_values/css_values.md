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
uid: 2026-12-27-css-values
---

# CSS custom properties and calc()

- [Decision and reason](#decision-and-reason)
- [Context](#context)
- [Architecture](#architecture)
- [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

**Custom properties** (`--gap: 24px`) are stored on the element whose rules set them. To find one, look on the element itself, then on its parent, and so on up to the root. This gives inheritance without copying anything.

**`var(--gap)`** is replaced by the property's text before the declaration is read. The rest of the CSS code never sees a `var()`.

- `var(--gap, 10px)` uses the text after the comma when `--gap` is not found.
- A value may contain further `var()`s, up to 16 deep. That limit also stops a property that refers to itself.
- If a `var()` cannot be replaced, the whole declaration is ignored.

**`calc()`** becomes a length that is a sum of units: so many px, %, vw, vh, em and rem. Any mix of `+`, `-`, `*`, `/` and brackets that CSS allows for a length reduces to such a sum.

- The length type becomes a tagged union: a plain length as today, or a calc sum.
- The sum is turned into pixels during layout, as plain lengths are, so percentages and window resizing keep working.
- A `calc()` that is malformed is ignored with its declaration. `min()`, `max()` and `clamp()` are not supported, and are ignored the same way.

## Context

This is step 4 of the [reference page plan](../reference_page_target/reference_page_target.md#the-plan), in stage 3 of [the pipeline](../../logic/the_pipeline/the_pipeline.md#stages).

Nearly every colour and size on the reference page is a `var()`, and its main widths and heights are `calc()`s over them:

```css
.main { min-height: calc(100vh - var(--header-height) - var(--footer-height)) }
```

Working `calc()` out to pixels while reading the style was the alternative. It is simpler, but a percentage is not known until layout, and `100vh` would keep its old value after a window resize.

## Architecture

![An element's matched rules are read twice. First, custom properties are stored on the element. Then each other declaration has its var() replaced with text, found on the element or its ancestors, and is read as a value: a colour, a keyword, or a length. A length is a tagged union, either plain or a calc sum, and layout turns it into pixels.](css_values.drawio.png)

Diagram source: [css_values.drawio](css_values.drawio)

Both parts follow the rule order in [css_selectors.md](../css_selectors/css_selectors.md#architecture): the strongest `--gap` wins, as for any property.

## Consequences

- Values such as `margin: var(--gap)0 calc(var(--gap) * 2)` have no space between some of their parts. Splitting a value into parts must allow for that.
- Every length takes 16 bytes more, about 0.4 KB for each element. On bbc.com that is about 1 MB.
- When a `var()` cannot be replaced, Firefox uses the inherited or initial value; here the next weaker rule applies. The reference page has no such case.
- Text and link colours will show at once. Widths set by `max-width` and `min-height` still wait for step 6, and the page background for step 12.

---

(c) 2026 by dbj@dbj.org | MIT license
