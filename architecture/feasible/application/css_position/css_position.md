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
status: tbd
uid: 2027-01-02-css-position-absolute
---

# CSS position: absolute

- [CSS position: absolute](#css-position-absolute)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [v1 scope](#v1-scope)
  - [Roadmap](#roadmap)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio
> The architecture diagram for this AADR is not drawn yet -- text only below, pending a drawio pass before this is marked done.

## Decision and reason

`tag->style.position` is already parsed (`include/css/parser.h`, `src/css/declarations.c`) but nothing in layout reads it, and `top`/`right`/`bottom`/`left` are not parsed at all. A real browser, measured by CLAUDE on politika.rs with every CSS feature toggled off one at a time, found `position` responsible for the largest single share of elements that change appearance: 178 of 1774 visible elements, more than any other feature. It is the leading suspect for why the page "looks ridiculous" (DBJ, 2027-01-02): overlay titles, image overlays, author pictures and the two digital-edition boxes all take up their own space in normal flow instead of floating over what they belong on.

The decision is to give `position: absolute` its own out-of-flow placement pass, keyed by a containing block's own separate list of its positioned descendants -- not by leaving the box in its parent's ordinary child chain and adding a skip-check to every layout algorithm that walks it. `src/renderer/layout.c`'s flex and grid code walks `topology.child` about 20 times; checking `style.position` in each would be the same feature sprinkled through 20 call sites instead of kept in one place.

## Context

- [zoom_is_real_test.md](../../logic/zoom_is_real_test.md) already lists "layout reads geometry it shouldn't, while painting computes layout it shouldn't" as the standing defect this repo is working down; this AADR is square in that territory.
- [layout_behavior.md](../layout_behavior/layout_behavior.md) defines `layout_parent_relation` (`PARENT_ORDINARY`, `PARENT_FLEX_GRID_ITEM`) and `make_behavior()`. This AADR deliberately does not add a third relation there: an absolutely positioned box is not sized by any parent's flow/flex/grid algorithm at all, so it does not belong in that enum's question ("which algorithm sizes me"). It answers a different question ("who walks me"), covered below.
- Found via the bus exchange between SPECULUS and CLAUDE, 2027-01-02 16:16 to 17:19 (`/home/dbjdbj/REPOS/DBJ-AI-RUNTIME/COMMS/speculator/transcript.json`): CLAUDE's codebase read of `add_content()`, `flex_layout.c`/`grid_layout.c`, `move_layout()`, `translate_boxes()`, `render_layout()` and `print_layout_tree()` is the basis for the "Architecture" section below.

## Architecture

Every `layout_node` that can be a containing block gains one more list, alongside `topology.child`/`next`: its positioned descendants, in document order. Call it `positioned` below; the exact field name is an implementation detail, not part of this decision.

`add_content()` (topology build time) decides, for each box whose tag has `position: absolute`, which node's `positioned` list it joins: the nearest ancestor `layout_node` whose tag has `position` other than `static`, or the page's own window-sized root rect when no ancestor is positioned. The box is appended there instead of to its DOM parent's ordinary sibling chain, and it must not end the inline run it would otherwise have been part of -- the same rule a real browser applies: an absolutely positioned element is taken out of the flow without breaking the flow around it.

Two walks, not one:

| Walk | Sees `topology.child`/`next` (ordinary flow/flex/grid) | Sees a node's `positioned` list |
|---|---|---|
| `layout_block()`, `bfc_layout()`, flex layout, grid layout | yes, unchanged | no |
| `move_layout()`, `translate_boxes()`, `render_layout()`, `print_layout_tree()` | yes, unchanged | yes, walked after the ordinary children |

Painting a containing block's `positioned` list after its ordinary children is also the CSS rule for `z-index: auto`: later-painted is "on top". That happens to be correct, unmodified, for every one of the 22 title-absolute, 10 image-overlay and 4 author-picture elements CLAUDE measured. It is not correct for one case: the two digital-edition boxes, where the earlier one in the list must be the one on top. Real `z-index` is the fix for that case and is explicitly out of v1 scope (see Roadmap).

Placement, once a containing block's own geometry is final:

- The containing block is that ancestor's **padding box**, not its content box.
- With no positioned ancestor, the containing block is a window-sized rect at the top of the page -- not the page's root element's own box, which can differ (its `bottom: 0` means the bottom of the viewport-sized rect, not the bottom of the document's content).
- `top`/`right`/`bottom`/`left` are parsed as `css_length`: pixels, percentage of the containing block's matching dimension, and negative values all resolve the same way ordinary lengths already do elsewhere.
- The `inset` shorthand sets all four.
- `width`/`height`: explicit value, `100%`, or `auto` (falls back to measured/natural size, the same as an ordinary box). `box_height()` cannot be used for `height: 100%` here, since it gives up once the containing block's own height is `auto` -- by the time this pass runs the containing block's rect is already final, so its finished rect is read directly instead.
- If both `left` and `right` are set and `width` is `auto`, the box stretches to fill the gap between them (the CSS over-constrained-width rule).
- If both offsets on an axis are `auto`, the box keeps the position it would have had in flow. No element among those measured needs this, so v1 takes the parent's content-box corner as that position, rather than computing a real static position.
- `transform: translate(...)` is applied after the offsets are resolved, on top of them -- 22 of the title-absolute elements use `translate(-50%, ...)` for centering.
- `::before`/`::after` content nodes are ordinary nodes in this codebase's DOM already, so they need no special case; 102 `.img-responsive-holder::after` elements on the measured page are absolute.
- An absolutely positioned box can itself be the containing block for a further absolutely positioned descendant. Outer boxes are placed before inner ones: a containing block's `positioned` list is resolved before recursing into any of its own entries that are themselves containing blocks.

## v1 scope

In: `position: absolute`, the placement rules above, `::before`/`::after` participation, nesting.

Out, each its own future, smaller item: `z-index`/stacking contexts (one known case needs it), `position: fixed`, `position: sticky`.

## Roadmap

v2, not this AADR: real `z-index` ordering within a `positioned` list, replacing the document-order assumption; `position: fixed` (viewport-relative, ignores scroll); `position: sticky`.

## Consequences

- `layout_node` gains one more list and one more allocation-tracking concern, same shape as its existing lists.
- No change to `layout_parent_relation`, `layout_behavior`, or any existing `-Wswitch-enum`-checked switch over them: absolutely positioned boxes are kept out of those algorithms entirely, rather than adding a case to every one of them.
- `compute_geometry()` gains an ordering requirement it does not have today: a containing block's own geometry must be final before its `positioned` list is placed, and an outer positioned box before any nested one.
- No change to HTML parsing, to the flex or grid algorithms themselves, or to any element that is not `position: absolute`.

---

(c) 2026 by dbj@dbj.org | MIT license
