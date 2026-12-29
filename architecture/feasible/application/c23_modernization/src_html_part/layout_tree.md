---
version: 0.1
author: dbj@dbj.org
description: C23 pass detail — src/html's layout_tree group (layout_tree.c)
statuses:
  - tbd
  - doing
  - done
  - none
status: done
uid: 2026-12-29-c23-src-html-layout-tree
---

# layout_tree — layout_tree.c

Part of [src_html_part.md](src_html_part.md). Pipeline stage 4: the
styled DOM tree in, the layout tree out — the boxes to be laid out,
without positions yet. This is also the file
[layout_rethink.md](../../../logic/layout-rethink/layout_rethink.md)'s
own open question is about (whether `layout_node` should become a
tagged union); that question is untouched here, see
[src_html_part.md](src_html_part.md)'s "Decision and reason".

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | step | status | comment |
|---|---|---|---|
| 1 | enum underlying type | <b class="dbj_none"></b> | no file-local enum here |
| 2 | `bool` flags | <b class="dbj_none"></b> | `is_replaced`/`is_white_space`/`is_details`/`takes_no_space` already return `bool` — only the names are camelCase |
| 3 | snake_case rename | <b class="dbj_done"></b> | the table below, done; no stray cross-file references found |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | `is_replaced`, `is_white_space`, `is_details`, `takes_no_space`, `summary_of` — predicates and a lookup, every call site already consumes the result. `append_layout_node`/`add_content` build the tree by side effect and stay unmarked; `make` rebuilds with zero warnings |

## Rename list

| old | new |
|---|---|
| `appendLayoutNode` | `append_layout_node` |
| `isReplaced` | `is_replaced` |
| `isWhiteSpace` | `is_white_space` |
| `isDetails` | `is_details` |
| `summaryOf` | `summary_of` |
| `takesNoSpace` | `takes_no_space` |
| `addContent` | `add_content` |

No naming collision in this group.

---

(c) 2026 by dbj@dbj.org | MIT license
