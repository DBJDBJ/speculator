---
version: 0.5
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
status: doing
uid: 2026-12-29-layout-rethink
---

Caveat Emptor: by `tbd` in here we mean: the problem is found and written down, the fix is not decided. This document is the record of what went wrong when a decision *was* attempted — see [html_part.md, step 4](../../application/c23_modernization/html_part.md) — not yet the decision itself.

**Update, 2027-01-01: Step 1 has since been implemented** (`5ea72fc`, "Implement Step 1: declare Behavior on layout_node", 2026-12-30 — one day after this document was first written, and not reflected in it until now). [Current: what was found](#current-what-was-found), just below, describes the problem as it stood *before* that commit: identity declared, parent-relation and text-line-relation only assumed. That is no longer the state of the code. `layout_node::behavior` (`include/html/layout.h`) is a real, declared field, set once by `make_behavior()` from the exhaustive `layout_type`/`layout_parent_relation`/`layout_text_line_relation` triple, and read as the discriminant at real call sites — `src/html/layout.c`'s `is_in_line()` (the text-line-relation question) and `left_margin()` (the parent-relation question) both switch or compare on `node->behavior`, not on identity alone. Steps 2 (LayoutWorker) and 3 (the visitor pair) are still exactly as described below: not started, no code for either.

# Layout rethink

- [Layout rethink](#layout-rethink)
  - [Current: what was found](#current-what-was-found)
    - [Why the obvious fixes failed](#why-the-obvious-fixes-failed)
    - [Current logical architecture (what was found)](#current-logical-architecture-what-was-found)
  - [Future: a gradual evolution](#future-a-gradual-evolution)
    - [Step 1 -- Behavior, declared on LayoutNode](#step-1-behavior-declared-on-layoutnode)
    - [Step 2 -- eight LayoutWorker types](#step-2-eight-layoutworker-types)
    - [Step 3 -- a visitor pair: LayoutVisitorBuilder and LayoutVisitorWorkerUser](#step-3-a-visitor-pair-layoutvisitorbuilder-and-layoutvisitorworkeruser)
  - [What would have to happen first](#what-would-have-to-happen-first)
  - [Related: Tab's own naming collision](#related-tabs-own-naming-collision)
  - [Implementations](#implementations)

## Current: what was found

Layout's job is to produce a 2D topology of the page: where each box and line sits, what contains what, what is adjacent to what. Every layout node's rectangle (`x, y, w, h`) is that topology. The classifications below are not alternatives to it — they are what decides *how* each node's rectangle gets computed and how it relates to its neighbors within that space.

The layout tree's nodes carry one declared classification: **identity** — which of five kinds a node is (a box, a text run, plain text, a line break, or a list marker). That is the only classification the model declares.

But the system also depends on two more classifications that nothing declares, and they are not one thing wearing two names — they are independent of each other, as well as of identity:

- **Parent-relation**: ordinary node, or flex/grid item — how a node is sized by its parent. Meaningful only for a node directly placed by a box (in block, flex, or grid flow); not meaningful for a node that is itself a text line's content, below.
- **Text-line-relation**: none, owns a text line, or is a text line's content — how a node relates to a line of text. Meaningful for every node: a text run always owns a text line; plain text, a line break, and a list marker are always a text line's content; a box is a text line's content when it sits inline inside someone else's text line (an image among text), otherwise none.

These are genuinely independent, not just two names for one thing: a text run that stands directly inside a flex box is, at once, a flex/grid item by parent-relation *and* the owner of a text line by text-line-relation — both true of the same node at the same time. A single-valued classification cannot hold both; it can only hold one, which is exactly what today's model does, informally, wherever it checks "is this a flex item" or "does this own a text line" as if only one could ever be true.

That is the logical error this document exists to record: one classification is modeled and checked; two more, equally real, are not modeled at all — only assumed, and conflated with each other as if they were a single thing.

### Why the obvious fixes failed

Two ways of making identity exhaustive — giving every kind of node its own separate representation — were tried on paper, against the system as it stands. Both failed, because both left parent-relation and text-line-relation exactly as unmodeled as before.

**Attempt 1 — separate every identity.** Looked obvious: it mirrors identity's own already-declared, already-exhaustive classification. Fails because neither parent-relation nor text-line-relation lines up with identity — confining either one's data to one identity's representation makes it unreachable exactly when that classification turns out to belong to a different identity. Not a refactor: a silent error, because nothing was ever checking either classification's own boundary to begin with.

**Attempt 2 — separate only the one pair that looked exclusive.** Smaller, so it looked safer. Fails too, and for a second reason now visible: it still treats parent-relation and text-line-relation as one thing to separate out together, when a node can carry one value from each at once. Elsewhere in the system, behavior that is supposed to apply to every identity alike still assumes this data is safe to treat uniformly, with nothing checking either classification's boundary there either.

### Current logical architecture (what was found)

> Diagramming tool used: drawio (DBJ: Irrelevant)

![Identity is a declared, exhaustive classification of the layout node; role is a second, equally load-bearing classification that is never declared, only assumed safe everywhere -- the logical error this document records.](layout_rethink_current.drawio.png)

Diagram source: [layout_rethink_current.drawio](layout_rethink_current.drawio)

## Future: a gradual evolution

Not one redesign but three steps, each a prerequisite for the next, evolutionary rather than revolutionary. None of this is decided; this is the staged shape the decision would take if it goes this way. Identity, parent-relation, and text-line-relation, defined in [Current](#current-what-was-found), are a triple for every layout node — that triple is named **Behavior**.

Most combinations the three classifications could in principle form are not real states a node can be in: parent-relation is only meaningful when text-line-relation is not "is a text line's content" (a node placed by a run isn't also being sized by a flex/grid/block parent in that sense), and only identity box or text run ever carries parent-relation at all. Working through every identity against what the current system actually does leaves **eight** reachable Behaviors:

| # | Identity | Parent-relation | Text-line-relation | Behavior ID |
|---|---|---|---|---|
| 1 | Box | Ordinary node | None | box_ordinary_none |
| 2 | Box | Flex/grid item | None | box_flexgrid_none |
| 3 | Box | not applicable | Is a text line's content | box_text_line_content |
| 4 | Text run | Ordinary node | Owns a text line | textrun_ordinary_owns |
| 5 | Text run | Flex/grid item | Owns a text line | textrun_flexgrid_owns |
| 6 | Plain text | not applicable | Is a text line's content | plaintext_text_line_content |
| 7 | Line break | not applicable | Is a text line's content | linebreak_text_line_content |
| 8 | List marker | not applicable | Is a text line's content | listmarker_text_line_content |

Behavior 5 is the proof case from [Current](#current-what-was-found): a text run that is, at once, a flex/grid item and the owner of a text line — the one state the old single-valued Role could never have represented.

> **Text-line-relation, invented here.** Paired with "parent-relation": both name an axis by what the node is related *to* — parent-relation is the node's relation to its parent (sized as an ordinary node, or as a flex/grid item); text-line-relation is the node's relation to a line of text (owns one, is content of one, or neither). Neither term exists anywhere in the actual code; both are descriptive names introduced for this LADR, consistent with the rule it already follows — describing the domain-modeling classifications discovered behind the code, not code vocabulary. "Text-line" rather than plain "line" to avoid collision with this codebase's other use of "line": a CSS Grid line, the divider between tracks.

### Step 1 -- Behavior, declared on LayoutNode

The smallest step that closes the logical error: Behavior becomes one declared field on the existing layout node, holding one of the eight reachable values above. Nothing about the node's shape, its allocation, or the tree changes otherwise — only that parent-relation and text-line-relation, previously assumed by convention and conflated with each other, are now exhaustive and checked the same way identity already is.

![LayoutNode keeps its shape and gains one declared field, Behavior -- the triple (identity, parent-relation, text-line-relation) -- closing the logical error Current records.](layout_rethink_step1_behavior.drawio.png)

### Step 2 -- eight LayoutWorker types

Once Behavior exists as a real, computed value, a second step becomes possible: one fixed prototype per reachable Behavior — a LayoutWorker — instead of switching on Behavior inline wherever it is needed. Eight prototypes, not instances; a lookup table, not a type hierarchy. Close to object orientation in that a LayoutWorker carries dispatch, the way a vtable would — but there are exactly eight, fixed, chosen by looking up Behavior, with no instances and no inheritance.

![LayoutWorker is one of eight fixed prototypes, selected by Behavior -- a dispatch table keyed on a declared, exhaustive triple, not a type hierarchy.](layout_rethink_step2_workers.drawio.png)

### Step 3 -- a visitor pair: LayoutVisitorBuilder and LayoutVisitorWorkerUser

Two walks already exist in the system today: one that builds and measures the layout tree, one that reads the finished tree to draw it. Once Behavior and LayoutWorker exist, each walk becomes a visitor dispatching through the same eight workers — **LayoutVisitorBuilder** for the build walk, **LayoutVisitorWorkerUser** for the walk that uses what was built. One operation per visitor, looked up in the same table, not a third, separate thing.

![LayoutVisitorBuilder and LayoutVisitorWorkerUser are a pair of visitors, each dispatching its own operation through the same eight LayoutWorker prototypes, keyed on Behavior.](layout_rethink_step3_visitors.drawio.png)

## What would have to happen first

Before Step 1 can start, every place in the system that currently depends on parent-relation or text-line-relation by convention needs to be found and made to check Behavior explicitly instead of assuming either one. That is itself a decision, with its own risk (a missed case silently keeps relying on stale or reinterpreted data), not a safe precondition to assume here.

## Related: Tab's own naming collision

Not a layout-node problem, but the same codebase and worth a pointer: the tree this document is about is owned, for its whole lifecycle, by the single most-referenced type in the codebase — renamed during the C23 pass over `include/browser`, the one genuinely hard naming call that series has hit. See [browser_part.md](../../application/c23_modernization/browser_part.md) for that decision and its reasoning. Whatever this document's own role-aware redesign eventually lands on has to fit inside that type's lifecycle as it stands now, not as it stood when this document was first written.

## Implementations

| Implementation | Status | Described in |
|---|---|---|
| Identity declared, role left as a convention | superseded | [Current](#current-what-was-found) describes this, the state before `5ea72fc` |
| Separate storage per identity only | rejected | [Current](#why-the-obvious-fixes-failed), attempt 1 |
| Separate storage for the one pair that looked exclusive | rejected | [Current](#why-the-obvious-fixes-failed), attempt 2 |
| Behavior declared on LayoutNode | done | [Future](#step-1-behavior-declared-on-layoutnode), step 1 -- `layout_node::behavior`, `make_behavior()`, used by `is_in_line()`/`left_margin()` (`src/html/layout.c`) |
| Eight LayoutWorker types | tbd | [Future](#step-2-eight-layoutworker-types), step 2 |
| LayoutVisitorBuilder / LayoutVisitorWorkerUser pair | tbd | [Future](#step-3-a-visitor-pair-layoutvisitorbuilder-and-layoutvisitorworkeruser), step 3 |

---

(c) 2026 by dbj@dbj.org | MIT license
