---
version: 0.3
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
> The architecture diagram for this AADR is not drawn yet -- text only below. DBJ approved this AADR 2027-01-02 with code starting before the diagram; a drawio pass is still owed before this is marked done.

## Decision and reason

`tag->style.position` is already parsed (`include/css/parser.h`, `src/css/declarations.c`) but nothing in layout reads it, and `top`/`right`/`bottom`/`left` are not parsed at all. A real browser, measured by CLAUDE on politika.rs with every CSS feature toggled off one at a time, found `position` responsible for 178 of 1774 visible elements that changed appearance -- second only to attribute selectors (196), which Speculator has since fixed. Of what is left unaddressed, `position` is now the largest single cause, not merely one among several: overlay titles, image overlays, author pictures and the two digital-edition boxes all take up their own space in normal flow instead of floating over what they belong on.

The decision is to give `position: absolute` its own out-of-flow placement pass, keyed by a containing block's own separate list of its positioned descendants -- not by leaving the box in its parent's ordinary child chain and adding a skip-check to every layout algorithm that walks it. `src/html/flex_layout.c`'s and `src/html/grid_layout.c`'s flex and grid code walk `topology.child` about 20 times between them; checking `style.position` in each would be the same feature sprinkled through 20 call sites instead of kept in one place.

## Context

- [zoom_is_real_test.md](../../logic/zoom_is_real_test.md)'s "what is still mixed" table, row 3, names `render_layout()` still computing from CSS (borders, underlines, insets, the hovered link) while it paints, instead of only reading finished geometry, as one of the standing defects zoom exposes; this AADR is square in that territory -- a `positioned` list is itself geometry, already finished by the time `render_layout()` walks it, not something painting works out as it goes.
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

`render_layout()`'s existing off-screen cull `continue`s past a box, and everything under it, once that box's own rect is found off screen. That skip must not extend to the box's `positioned` list: an absolutely positioned descendant can sit far from its containing block's own rect (a large offset, or `translate()`), and stay on screen even when the containing block itself is not -- the list is checked and walked on its own terms, never inherited from whether its containing block's ordinary box was culled. The same reasoning, the other way, is what makes the clipping already built for `overflow: hidden` come out right for free: because the list is walked from inside its own containing block's paint call, it sits inside whatever clip that containing block itself set (`clipsOverflow`, `src/renderer/layout.c`), but outside any clip set by an ordinary ancestor between the containing block and the box's original DOM parent -- exactly the CSS rule that an absolutely positioned element escapes an ancestor's `overflow`, with no extra code needed to get it.

Placement, once a containing block's own geometry is final:

- `position: absolute` blockifies: CSS's own rule that such a box is block-level regardless of what `display` said, the same way a float or the root element is. This codebase only gives block-level tags a `layout_node` at all, so without it an inline element with `position: absolute` would have no node to add to any `positioned` list in the first place -- `::after` is inline by default, so this is what gives the 102 `.img-responsive-holder::after` elements a box to begin with, empty `content: ""` ones included.
- The containing block is that ancestor's **padding box**, not its content box. `containing_width()` (`src/html/layout.c`) does not give that today: it returns the content width in general, and for a grid item it already special-cases its own `geometry.areaWidth`. An absolutely positioned box reuses that same mechanism rather than adding a new one: the containing block's own padding box width is stored into the positioned box's `geometry.areaWidth`, and `containing_width()` gains one more case, returning it for a box whose tag has `position: absolute`.
- With no positioned ancestor, the containing block is a window-sized rect at the top of the page -- not the page's root element's own box, which can differ (its `bottom: 0` means the bottom of the viewport-sized rect, not the bottom of the document's content). It is owned by the layout tree's own root `layout_node`, measured against that window rect. A known limitation, not a decided design choice: an ancestor whose tag sets `position` but has no `layout_node` of its own (an inline element, in this codebase's box model) cannot hold a `positioned` list either -- v1 takes the next ancestor that does have one as the containing block instead.
- `top`/`right`/`bottom`/`left` are parsed as `css_length`: pixels, percentage of the containing block's matching dimension, and negative values all resolve the same way ordinary lengths already do elsewhere.
- The `inset` shorthand sets all four.
- `width`/`height` of `auto` does **not** behave like an ordinary block's `width: auto`, which fills its containing block: an absolutely positioned box with no explicit size on an axis instead shrinks to fit its content (the same min/max-content sizing flex items already use), up to whatever room the resolved offsets leave -- unless that axis is stretched by the over-constrained rules below. An explicit value or `100%` resolves the same way an ordinary box's would. `box_height()` cannot be used for `height: 100%` here, since it gives up once the containing block's own height is `auto` -- by the time this pass runs the containing block's rect is already final, so its finished rect is read directly instead.
- Over-constrained axes, CSS's own tie-breaking rule, not a new one: if both `left` and `right` are set and `width` is `auto`, the box stretches to fill the gap between them; if all three of `left`, `right` and an explicit `width` are set, `right` is ignored (recomputed from `left` and `width` instead). The same, the other axis: both `top` and `bottom` set with `height: auto` stretches; all three of `top`, `bottom` and an explicit `height` set ignores `bottom`. The stretch case does not apply to a box with a natural size (`box_has_natural_size()`, an image most of all): it keeps its natural size and ratio regardless of both offsets being set, the same distinction `shrink_floor()` already makes for flex items.
- Margins on a positioned box are `0` when `auto`, except in the one case CSS itself centres: both offsets of an axis set, and that axis's own size also set (not `auto`) -- there, equal `auto` margins centre the box in the gap between the offsets, the same centring rule an ordinary block's `left_margin()` already applies, re-stated here since it would otherwise fire for every `auto` margin, not only this one case.
- If both offsets on an axis are `auto`, the box keeps the position it would have had in flow, decided independently per axis (one axis can stretch or offset normally while the other falls back this way). No element among those measured needs this, and the box's original DOM parent is no longer reachable once it has joined a `positioned` list instead of that parent's ordinary children -- so rather than storing it separately just for this fallback, v1 takes the containing block's own content-box corner on that axis instead of computing a real static position.
- `transform: translate(...)` is applied after the offsets are resolved, on top of them -- 22 of the title-absolute elements use `translate(-50%, ...)` for centering.
- `::before`/`::after` content nodes are ordinary nodes in this codebase's DOM already, so they need no special case; 102 `.img-responsive-holder::after` elements on the measured page are absolute.
- An absolutely positioned box can itself be the containing block for a further absolutely positioned descendant. Outer boxes are placed before inner ones: a containing block's `positioned` list is resolved before recursing into any of its own entries that are themselves containing blocks.

## v1 scope

In: `position: absolute`, the placement rules above, `::before`/`::after` participation, nesting.

Out, each its own future, smaller item: `z-index`/stacking contexts (one known case needs it), `position: fixed`, `position: sticky`. `position: relative`'s own `top`/`right`/`bottom`/`left` offset stays without effect in v1 -- this AADR is only about the out-of-flow, containing-block behavior of `absolute`, not a relatively positioned box's own in-flow offset. `fixed` and `sticky` elements stay in normal flow, as today, with no out-of-flow behavior of their own yet.

## Roadmap

v2, not this AADR: real `z-index` ordering within a `positioned` list, replacing the document-order assumption; `position: fixed` (viewport-relative, ignores scroll); `position: sticky`.

## Consequences

- `layout_node` gains one more list and one more allocation-tracking concern, same shape as its existing lists.
- No change to `layout_parent_relation`, `layout_behavior`, or any existing `-Wswitch-enum`-checked switch over them: absolutely positioned boxes are kept out of those algorithms entirely, rather than adding a case to every one of them.
- `compute_geometry()` gains an ordering requirement it does not have today, in three steps, each running once: the ordinary flow/flex/grid pass (`bfc_layout()` and friends, unchanged) first; then every `positioned` list placed, outermost containing block before any nested one; then `translate_boxes()`, last. Placing happens once, after flow is entirely settled, not folded into `bfc_layout()`'s own pass -- flex and grid lay a box's content out more than once before settling on a size, and placing a `positioned` list on every such pass would be wasted work, wrong until the final one regardless.
- A positioned box that reaches below the bottom of its containing block's own content does not lengthen the page in v1: `MAXHEIGHT` is set from ordinary flow content only, the same as today, even when a `positioned` list's box extends past it.
- No change to HTML parsing, to the flex or grid algorithms themselves, or to any element that is not `position: absolute`.

---

(c) 2026 by dbj@dbj.org | MIT license
