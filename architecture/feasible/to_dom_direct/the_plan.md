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
uid: 2026-12-27-to-dom-direct-plan
---

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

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
| 1 | Prove `dom_parse()` works in isolation | <b class="dbj_done"></b> | n/a | [`dom_node.h`](dom_node.h), [`dom_parse.c`](dom_parse.c) | The POC already in this folder. Nothing below depends on more POC work, only on moving and adapting what's here. |
| 2 | Replace `dom_node.h`'s placeholder `Styles`/`HtmlElement` with Speculator's own | <b class="dbj_done"></b> | n/a (prep) | `dom_node.h`, `Makefile`; real types in `include/CSS/parser.h`, `include/HTML/html_element.h` | `html_element_make()` now calls the real `htmlElementFromName()`, copying the slice into a stack buffer first since that function wants a NUL-terminated string; verified against 10 real tag names (case-insensitive) plus two unlisted ones, all matching. `dom_parse.c` itself needed no change. The `Makefile` now links in `src/HTML/html_element.c` and the real headers' own dependencies (`corelib`, SDL2). `dom_node.h`'s own `dbj_str_slice` is still the POC's placeholder, not Speculator's `corelib/dbj_str_slice.h` — a different shape, left for a later step. |
| 3 | Give `dom_parse()` a tagged-union result instead of its ad hoc `{root, error, offset}` struct | <b class="dbj_done"></b> | n/a (prep) | `dom_parse.c`; `corelib/dbj_result.h` | `dom_result` is now `DBJ_MAKERESULT_DECL(Dom, dom_node *)`: OK carries `ok.my_value` (the root), ERR carries `err.{code,location,message}` with a single shared code (`DOM_ERR_PARSE`) since the parser already reports one reason string per failure. The old `offset` field is gone from the public type — `dom_parse()` now turns it into a line number itself and folds `"line N: reason"` into `err.message` via `DBJ_RESULT_ERR_RT`, so a caller gets a ready-to-print message with no separate byte-offset bookkeeping. Verified: `make clean && make` zero warnings; `sample.html` still parses to the same tree through `r.ok.my_value`; a deliberately broken `<div><p>hi</div>` input reports `line 1: closing tag does not match` through `r.err.message`. |
| 4 | Pass the repo's C23 idioms over `dom_node.h`/`dom_parse.c`: `static` array params, `defer`, stack over heap where it fits | <b class="dbj_done"></b> | n/a (prep) | `dom_node.h`, `dom_parse.c`; `corelib/dbj_defer.h` | **`static` array params**: `slice_make()` (`dom_node.h`), `dom_parse()` and `put_utf8()` (`dom_parse.c`) now spell their pointer+length pairs as `T buf[static len]`, per principle 9 — which also meant reordering each one's parameters to put the length first, since the bound's identifier must already be in scope: `main`'s own `char *argv[static argc + 1]` puts `argc` before `argv` for the same reason, so `dom_parse(len, src)` replaces `dom_parse(src, len)` (and likewise for `slice_make`), not just the one signature. Every call site updated to match; the "USE FROM YOUR PROGRAM" doc comment too. **`defer`**: added to the demo `main()` only — `dom_free(root)` now runs via `defer` right after `root` is obtained, the textbook defer shape (acquire once, release however the scope is left) and the same pattern `corelib_smoke_test.c` already uses. The library functions themselves (`dom_parse()`, `dom_attrs()`, `dom_decode()`) were reviewed and left alone: each already converges on one shared cleanup-or-return point without scattered early returns, and the two cases that look like they'd want defer are actually ownership transfers out of the function (a node/attr is linked into the tree, or a decoded string is handed back through an out-param, before the function can fail) — `defer` unconditionally releasing at scope exit would fight that, not simplify it. **Stack over heap**: reviewed, nothing changed — every heap block here (`dom_node`, `dom_attr`, a decoded string) outlives the call that allocates it and becomes part of the tree `dom_free()` later walks node-by-node; the file's own MEMORY note already explains why that rules out an arena. `main()`'s one large buffer (`static char text[1 << 20]`) was already off the heap. Verified: `make clean && make` zero warnings; same `sample.html` and malformed-input checks as step 3 still pass. |
| 5 | Wire `dom_parse()` in where `tokenizeHTML()` + `buildDOM()` run today; `tab->DOM` becomes a `dom_node` tree | <b class="dbj_tbd"></b> | 1→2, merged | `src/HTML/parser.c`, `src/HTML/tokenizer.c` | The biggest single step. `TagNode` is referenced in 18 files today; `ItemNode` in 3. Both stay live until every caller below is moved off them. |
| 6 | Retarget `applyStyles()`/`parseStyle()` onto `dom_node` | <b class="dbj_tbd"></b> | 3 | `src/CSS/style.c`, `src/CSS/declarations.c`, `src/CSS/selectors.c` | Reads the stylesheet text stage 2 already collected; no behaviour change intended, only the node type it walks. |
| 7 | Retarget `buildLayout()` to build one `LayoutNode` per `dom_node` | <b class="dbj_tbd"></b> | 4 | `src/HTML/layout_tree.c`, `include/HTML/layout.h` | `LayoutNode->tag` keeps pointing back at its DOM node; only the pointed-to type changes. |
| 8 | Confirm `BFCLayout()` and `renderLayout()` need no change | <b class="dbj_tbd"></b> | 5-6 | `src/HTML/layout.c`, `src/renderer/page.c` | A verification step, not a code change: both stages only ever touch `LayoutNode`, per the Future State diagram. |
| 9 | Delete `ItemNode`, `tokenizeHTML()`, and the old `TagNode` struct, and every now-dead reference to them | <b class="dbj_tbd"></b> | cleanup | `include/HTML/tokenizer.h`, `include/HTML/parser.h`, plus whichever of the 18+3 files above still mention them | Only once every row above is done and nothing still calls the old names. |
| 10 | Run the bundled test-page suite and confirm no visual or behavioural regression | <b class="dbj_tbd"></b> | n/a | `pages/chapter.html` and its linked pages | Per the user guide: `make run`, Ctrl+E, `file://pages/chapter.html`. |
| 11 | Update `wire_to_pixels.md`'s Current State to match the new reality; mark its Future State as reached | <b class="dbj_tbd"></b> | n/a | [`wire_to_pixels.md`](wire_to_pixels/wire_to_pixels.md) | Current State becomes what Future State says today. Future State stays in the file, unremoved, as the record of what was decided and why — maintenance, the longest part of a software's life, needs that history on hand. |
| 12 | Merge `html_to_dom_direct` into `develop` | <b class="dbj_tbd"></b> | n/a | — | The point of all the rows above. |

---

(c) 2026 by Claude &amp; dbj@dbj.org | MIT license
