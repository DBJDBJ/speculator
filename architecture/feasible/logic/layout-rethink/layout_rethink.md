---
version: 0.1
author: dbj@dbj.org
description: Logical Architecture Decision Record (LADR)
statuses:
# tbd == To Be Decided
  - tbd
  - doing
  - done
# "not started", or "skip it for now"
  - none
# This LADR
status: tbd
uid: 2026-12-29-layout-rethink
---

Caveat Emptor: by `tbd` in here we mean: the problem is found and written
down, the fix is not decided. This document is the record of what went
wrong when a decision *was* attempted — see
[html_part.md, step 4](../../application/c23_modernization/html_part.md)
— not yet the decision itself.

# Layout rethink

- [Layout rethink](#layout-rethink)
  - [What is described, architected and decided](#what-is-described-architected-and-decided)
  - [Discoveries](#discoveries)
  - [Logical Architecture](#logical-architecture)
  - [Why it resists the obvious fix](#why-it-resists-the-obvious-fix)
  - [What would have to happen first](#what-would-have-to-happen-first)
  - [Related: Tab's own naming collision](#related-tabs-own-naming-collision)
  - [Implementations](#implementations)

## What is described, architected and decided

`layout_node` (`include/html/layout.h`) is the one struct this codebase
builds a layout tree out of. It carries a `layout_type type` tag —
`LAYOUT_BOX`, `LAYOUT_RUN`, `LAYOUT_TEXT`, `LAYOUT_BREAK`,
`LAYOUT_MARKER` — exactly the shape `dom_node`'s `kind` + tagged
`union` already uses elsewhere in this codebase. `layout_node` does
not get the union: every field for every variant sits flat on the one
struct, read and written by code that does not always check `type`
first.

Nothing here is decided yet. This document exists because
[html_part.md](../../application/c23_modernization/html_part.md)'s
step 4 went looking for the union and twice found a design that looked
safe, then wasn't.

## Discoveries

Two union designs were tried, on paper, against the code as it stands
today. Both failed, for different reasons.

**Attempt 1 — one union arm per `type` variant** (box, run, text,
break, marker). Looked obvious: it mirrors `dom_node`. Fails because
`measureWidth`/`settleItem`/`finishItem`/`stretchItem`
(`src/html/flex_layout.c`) and the grid `area`/`areaWidth`/`tracks`
fields are not keyed by `type` at all — they are keyed by "is this
node a flex or grid item," and an item can be a `LAYOUT_BOX` *or* an
anonymous `LAYOUT_RUN` (`measureWidth`'s own `item->tag ? &item->tag->style : nullptr`
guard exists specifically to handle a tagless `RUN` standing in as an
item). Sealing those fields into a `LAYOUT_BOX`-only arm makes them
unreachable exactly when the item is actually a `RUN` — not a refactor,
a silent runtime bug.

**Attempt 2 — union only the pair that looked genuinely exclusive**:
`lines`/`lastLine` (written only for `LAYOUT_RUN`) against `tracks[]`
(written only for a grid-container `LAYOUT_BOX`). Smaller, so it looked
safer. Fails too: `moveLayout` (`src/html/layout.c`, now `move_layout`)
walks a moved subtree — triggered by CSS `transform` on a box — and
reads `node->lines` unconditionally on *every* node type it visits,
relying on it always being `nullptr` for anything that isn't a `RUN`.
That reliance is true today only because nothing else ever writes
there. Overlapping that memory with `tracks[]`'s live integers would
make this generic read reinterpret real track-count data as a garbage
linked-list pointer — a crash, not a bug that shows up in a diff.

## Logical Architecture

```mermaid
flowchart TB
    subgraph key["Key"]
        direction LR
        K1[/"box = a struct or field group"/]
        K2["arrow = reads or writes"]
    end

    subgraph today["Today: layout_node, one flat struct"]
        LN["layout_node\ntype: layout_type"]
        ITEM["measuredWidth/In, settledWidth/Height,\nmeasured, settled, area, areaWidth, tracks\n-- read/written by whichever node IS a flex/grid item,\nBOX or an anonymous RUN"]
        LINES["lines, lastLine\n-- RUN only, by convention, not by type check"]
        GENERIC["move_layout, layout_page\n-- walk every node, every type,\nread .lines and reset .measured/.settled\nwith no type guard"]
    end

    LN --> ITEM
    LN --> LINES
    GENERIC -->|reads .lines on every type| LINES
    GENERIC -->|resets on every type| ITEM

    NOTE["Neither ITEM nor LINES can move into a type-keyed\nunion arm while GENERIC still reads them\nwithout checking type first."]
    GENERIC -.-> NOTE
```

## Why it resists the obvious fix

Both attempts fail for the same underlying reason: `layout_node` mixes
two different ideas of "what a node is." One is **identity** —
`type`, which variant of node this is. The other is **role** — is
this node a flex/grid item, is it the root of a line box — and role
cuts across identity: a `RUN` can hold item fields, a `BOX` can hold
line fields depending on what it contains. A tagged union keyed by
`type` can only split along identity. Splitting along role instead
would need the role itself tracked explicitly (its own flag or tag),
not inferred from which fields happen to be non-zero — a bigger change
than a union, and the actual redesign this LADR exists to eventually
decide.

## What would have to happen first

Before any union split is safe, the code that reads fields generically
— `move_layout`'s subtree walk over `.lines`, `layout_page`'s
`.measured`/`.settled` reset — needs to check `type` (or an explicit
role) before touching a field that would stop being universally
present. That is itself a decision, with its own risk (a missed call
site silently reads stale or reinterpreted data), not a safe
precondition to assume here.

## Related: Tab's own naming collision

Not a `layout_node` problem, but the same codebase and worth recording
next to it: [browser_part.md](../../application/c23_modernization/browser_part.md)'s
C23 pass over `include/browser` ran into the one genuinely hard naming
call this whole modernization series has hit. `Tab` (`include/browser/tabs.h`)
is what owns `layout_node`'s lifecycle — `tab->LAYOUT`, the root of the
tree this document is about, and `tab->layoutAllocations`, every node
`build_layout` and `free_layout` ever touch — and it is also the single
most-referenced type in the codebase: every function signature across
`html/`, `css/`, `renderer/` and `browser/` reads `Tab *tab`.

Plain case-folding (`Tab`→`tab`) is mechanically safe here — grep
confirms no bare global is already named `tab`, only function
parameters and locals, which C lets shadow a typedef name without
conflict — but it would make `Tab *tab` read as `tab *tab` at every
one of those call sites, the exact confusion `css_part.md` avoided by
giving `Position`/`Styles` a qualifier instead of a bare case-fold.
DBJ's resolution: the POSIX `_t` suffix, not a descriptive qualifier
and not a bare case-fold — `Tab`→`tab_t`, `TAB_STATE`→`tab_state_t`.
Recorded here because the next time this document's own "role-aware
redesign" question is picked back up, it will be `tab_t *tab`'s
lifecycle the redesign has to fit inside, not `Tab *tab`'s.

## Implementations

| Implementation | Status | Described in |
|---|---|---|
| `layout_node`: one flat struct, no union | current | this document |
| Tagged union, type-keyed | rejected | [Discoveries](#discoveries), attempt 1 |
| Tagged union, `lines`/`tracks` only | rejected | [Discoveries](#discoveries), attempt 2 |
| Role-aware redesign | tbd | not yet written; candidate input is whatever the `include/css` C23 pass turns up next |

---

(c) 2026 by dbj@dbj.org | MIT license
 