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
uid: 2026-12-29-layout-behavior
---

# Layout behavior

- [Layout behavior](#layout-behavior)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Why a switch on identity, not a lookup table](#why-a-switch-on-identity-not-a-lookup-table)
  - [Roadmap](#roadmap)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

`layout_node` gains one new declared field, `behavior`, created once per node by the factory `make_behavior` and read everywhere that today infers the same information by convention. A C enum names each of the eight reachable values; the factory is exhaustive over identity, not a table indexed by one.

```c
typedef enum : unsigned char
{
    PARENT_ORDINARY,          /* sized by an ordinary block parent */
    PARENT_FLEX_GRID_ITEM      /* sized by a flex or grid parent, directly */
} layout_parent_relation;

typedef enum : unsigned char
{
    TEXT_LINE_OWNS,                /* owns the line(s) of text beneath it */
    TEXT_LINE_CONTENT,             /* is content placed on another node's line */
    TEXT_LINE_NONE                 /* neither -- an ordinary block box with block children */
} layout_text_line_relation;

typedef enum : unsigned char
{
    BEHAVIOR_BOX_ORDINARY_NONE,
    BEHAVIOR_BOX_FLEXGRID_NONE,
    BEHAVIOR_BOX_TEXT_LINE_CONTENT,
    BEHAVIOR_TEXTRUN_ORDINARY_OWNS,
    BEHAVIOR_TEXTRUN_FLEXGRID_OWNS,
    BEHAVIOR_PLAINTEXT_TEXT_LINE_CONTENT,
    BEHAVIOR_LINEBREAK_TEXT_LINE_CONTENT,
    BEHAVIOR_LISTMARKER_TEXT_LINE_CONTENT
} layout_behavior;

/* identity decides which of parent/line actually vary; where only one value is ever
   possible for an identity, that identity's case does not ask for the other argument. */
[[nodiscard]] layout_behavior make_behavior(layout_type identity, layout_parent_relation parent, layout_text_line_relation line)
{
    switch (identity)
    {
    case LAYOUT_BOX:
        if (line == TEXT_LINE_CONTENT)
            return BEHAVIOR_BOX_TEXT_LINE_CONTENT;
        return parent == PARENT_FLEX_GRID_ITEM ? BEHAVIOR_BOX_FLEXGRID_NONE : BEHAVIOR_BOX_ORDINARY_NONE;
    case LAYOUT_RUN:
        return parent == PARENT_FLEX_GRID_ITEM ? BEHAVIOR_TEXTRUN_FLEXGRID_OWNS : BEHAVIOR_TEXTRUN_ORDINARY_OWNS;
    case LAYOUT_TEXT:
        return BEHAVIOR_PLAINTEXT_TEXT_LINE_CONTENT;
    case LAYOUT_BREAK:
        return BEHAVIOR_LINEBREAK_TEXT_LINE_CONTENT;
    case LAYOUT_MARKER:
        return BEHAVIOR_LISTMARKER_TEXT_LINE_CONTENT;
    }
}
```

No `default` case: `-Wswitch-enum` catches a sixth `layout_type` left unhandled here at compile time, per this repo's convention. A combination this document calls unreachable (a plain text node that is somehow a flex/grid item, say) is not representable as an output at all — `LAYOUT_TEXT`'s case never reads `parent`, so there is no path that could produce it, not a sentinel value standing in for one.

`make_behavior` is a factory for Behavior, not a discriminator over it: it switches on identity because, at the point it runs, no Behavior exists yet for anything to switch on. `layout_node` is what gets discriminated on Behavior — everywhere downstream (the LayoutWorker lookup in [Step 2](../../logic/layout-rethink/layout_rethink.md#step-2-eight-layoutworker-types), any future code reading `node->behavior`) treats the field this factory fills in as the exhaustive tag. Construction happens once, here; discrimination happens every time something reads `node->behavior` afterward.

## Context

[Visual Catalogue of 8 Behaviors](../../logic/layout-rethink/layout_behavior_catalogue.drawio.png)

[layout_rethink.md](../../logic/layout-rethink/layout_rethink.md) is the LADR this AADR carries out. It found that `layout_node` declares one classification, identity, and depends on two more that nothing declares — parent-relation (ordinary node or flex/grid item) and text-line-relation (none, owns a text line, or is a text line's content) — which are independent of each other and of identity, to the point that a text run standing directly in a flex box is, at once, a flex/grid item and the owner of a text line. Its [Step 1](../../logic/layout-rethink/layout_rethink.md#step-1-behavior-declared-on-layoutnode) is: declare the triple as one field, `behavior`, without otherwise changing `layout_node`'s shape, allocation, or tree. This AADR is that step, made concrete.

## Architecture

`layout_node` gains the one field:

```c
layout_behavior behavior; /* set once by make_behavior; read everywhere as the discriminant */
```

Parent-relation and text-line-relation are not stored on the node themselves — they are read off conditions already known where the node is built (is its parent's `displayInner` flex or grid; is it itself a run; is its parent a run), passed once into `make_behavior`, and the Behavior it returns is what gets stored. Nothing downstream ever re-derives parent-relation or text-line-relation again, or calls the factory again; it reads `node->behavior`.

See the LADR's [Step 1 diagram](../../logic/layout-rethink/layout_rethink_step1_behavior.drawio.png) for the conceptual shape `make_behavior` implements.

## Why a switch on identity, not a lookup table

An earlier draft of this decision indexed a 5×3×3 array by (identity, parent-relation, text-line-relation), with the thirty-seven cells nobody named defaulting to a `BEHAVIOR_UNREACHABLE` sentinel. Dropped, because that table's exhaustiveness is never checked by anything: `-Wswitch-enum` has no opinion on an array literal, so a sixth `layout_type` added later could leave a whole slab of the table silently zero-initialized — still `BEHAVIOR_UNREACHABLE` by default, still compiling clean, wrong only at run time. The `switch` on identity gets that check for free, the same way every other exhaustive switch in this codebase does, and it makes the unreachable combinations unrepresentable rather than merely unnamed: `LAYOUT_TEXT`'s case has no path that reads `parent`, so there is nothing for a caller to misread in the first place.

## Roadmap

Step 1 itself ends here: `behavior` exists and is correct. The call-site migration this section originally set aside as "its own pass, file by file" has since started, two commits the same day `behavior` was declared: `is_in_line()` (`src/html/layout.c`) no longer climbs to `node->parent->type == LAYOUT_RUN` to ask "is this node content of a line" — it switches on `node->behavior`, which already names that as `TEXT_LINE_CONTENT`. `left_margin()` no longer re-derives "is this box a flex/grid item" by walking up to `containing_box(node)` and checking its `displayInner` — it compares `node->behavior == BEHAVIOR_BOX_FLEXGRID_NONE` directly (and `containing_box`'s helper, once that was its only caller, went with it). Neither migration was a full sweep: each moved exactly one inference its own commit named, not every place parent-relation or text-line-relation might still be inferred by convention elsewhere in the codebase — that broader audit is still open, not assumed done by these two. [Step 2 and Step 3](../../logic/layout-rethink/layout_rethink.md#future-a-gradual-evolution) (LayoutWorker, and the LayoutVisitorBuilder/LayoutVisitorWorkerUser pair) remain later AADRs of their own, not started.

## Consequences

- `layout_node` grows by one byte (an `unsigned char`-backed enum); no change to its allocation or tree shape.
- `make_behavior` is a small, pure factory: called once per node, no per-call cost beyond a switch and a comparison or two.
- Two call sites that inferred parent-relation or text-line-relation by convention are migrated onto `node->behavior` (`is_in_line()`, `left_margin()`, both `src/html/layout.c`, see Roadmap); any others remaining are candidates for the same kind of pass, not yet found or counted.
- A sixth `layout_type`, or a new value for `layout_parent_relation` or `layout_text_line_relation`, forces `make_behavior` to stop compiling under `-Wswitch-enum` (for a new identity) or makes its `if`/ternary comparisons worth re-checking by hand (for a new parent/text-line value) — either way, a change here is caught, not silently absorbed.

---

(c) 2026 by dbj@dbj.org | MIT license
