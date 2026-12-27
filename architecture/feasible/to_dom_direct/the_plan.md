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
uid: 2026-12-27-to-dom-direct-plan
---

# The plan

[`wire_to_pixels.md`](wire_to_pixels/wire_to_pixels.md)'s Future State and
[`html_to_dom_direct.md`](html_to_dom_direct.md)'s POC say *what* the new
engine looks like. Neither says *in what order* to get there, and that
AADR's own Roadmap once said so explicitly: "nothing here is staged
work." This file is that staged work: one table, one row per step, each
row tracked to done before the next starts.

`develop` branch is untouched until the last row in this plan is done. All of it happens on
this branch, `html_to_dom_direct`.

"Pipeline stage" below is the six-stage pipeline numbered in
[wire_to_pixels.md](wire_to_pixels/wire_to_pixels.md)'s Future State —
network fetch, parse, apply styles, build layout tree, flow, paint —
not a stage of this plan. It says which of those six a row changes, so
this file stays anchored to that AADR's own numbering instead of
re-describing it.

| # | Step | Status | Pipeline stage | Key files | Notes |
|---|---|---|---|---|---|
| 1 | Prove `dom_parse()` works in isolation | done | n/a | [`dom_node.h`](dom_node.h), [`dom_parse.c`](dom_parse.c) | The POC already in this folder. Nothing below depends on more POC work, only on moving and adapting what's here. |
| 2 | Replace `dom_node.h`'s placeholder `Styles`/`HtmlElement` with Speculator's own | tbd | n/a (prep) | `dom_node.h`; real types in `include/CSS/parser.h`, `include/HTML/html_element.h` | The POC's header comment says these two are placeholders built for exactly this swap; nothing else in `dom_parse.c` should need to change. |
| 3 | Give `dom_parse()` a tagged-union result instead of its ad hoc `{root, error, offset}` struct | tbd | n/a (prep) | `dom_parse.c`; `corelib/dbj_result.h` | CLAUDE.md's "a result type based on tagged unions" principle; `corelib` already carries the type to use. |
| 4 | Pass the repo's C23 idioms over `dom_node.h`/`dom_parse.c`: `static` array params, `defer`, stack over heap where it fits | tbd | n/a (prep) | `dom_node.h`, `dom_parse.c`; `corelib/dbj_defer.h` | Core coding principles 7-9. Do this before wiring in, so what lands in `src/` is already in the target idiom. |
| 5 | Wire `dom_parse()` in where `tokenizeHTML()` + `buildDOM()` run today; `tab->DOM` becomes a `dom_node` tree | tbd | 1→2, merged | `src/HTML/parser.c`, `src/HTML/tokenizer.c` | The biggest single step. `TagNode` is referenced in 18 files today; `ItemNode` in 3. Both stay live until every caller below is moved off them. |
| 6 | Retarget `applyStyles()`/`parseStyle()` onto `dom_node` | tbd | 3 | `src/CSS/style.c`, `src/CSS/declarations.c`, `src/CSS/selectors.c` | Reads the stylesheet text stage 2 already collected; no behaviour change intended, only the node type it walks. |
| 7 | Retarget `buildLayout()` to build one `LayoutNode` per `dom_node` | tbd | 4 | `src/HTML/layout_tree.c`, `include/HTML/layout.h` | `LayoutNode->tag` keeps pointing back at its DOM node; only the pointed-to type changes. |
| 8 | Confirm `BFCLayout()` and `renderLayout()` need no change | tbd | 5-6 | `src/HTML/layout.c`, `src/renderer/page.c` | A verification step, not a code change: both stages only ever touch `LayoutNode`, per the Future State diagram. |
| 9 | Delete `ItemNode`, `tokenizeHTML()`, and the old `TagNode` struct, and every now-dead reference to them | tbd | cleanup | `include/HTML/tokenizer.h`, `include/HTML/parser.h`, plus whichever of the 18+3 files above still mention them | Only once every row above is done and nothing still calls the old names. |
| 10 | Run the bundled test-page suite and confirm no visual or behavioural regression | tbd | n/a | `pages/chapter.html` and its linked pages | Per the user guide: `make run`, Ctrl+E, `file://pages/chapter.html`. |
| 11 | Update `wire_to_pixels.md`'s Current State to match the new reality; mark its Future State as reached | tbd | n/a | [`wire_to_pixels.md`](wire_to_pixels/wire_to_pixels.md) | Current State becomes what Future State says today. Future State stays in the file, unremoved, as the record of what was decided and why — maintenance, the longest part of a software's life, needs that history on hand. |
| 12 | Merge `html_to_dom_direct` into `develop` | tbd | n/a | — | The point of all the rows above. |

---

(c) 2026 by Claude &amp; dbj@dbj.org | MIT license
