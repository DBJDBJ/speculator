---
version: 0.1
author: dbj@dbj.org
description: C23 pass detail — src/html's pipeline group (parser.c)
statuses:
  - tbd
  - doing
  - done
  - none
status: done
uid: 2026-12-29-c23-src-html-pipeline
---

# pipeline — parser.c

Part of [src_html_part.md](src_html_part.md). Despite the file name,
this is not the tokenizer (that's `dom_parse.c`, see
[parse.md](parse.md)) — it is the driver that ties pipeline stages 1
and 3 together: fetching linked resources, matching and applying
styles, and the four entry points the rest of the browser calls
(`create_dom`, `restyle_page`, `fit_page`, `free_page` — all already
snake_case, already declared in `include/html/parser.h`, untouched by
this pass).

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | step | status | comment |
|---|---|---|---|
| 1 | enum underlying type | <b class="dbj_none"></b> | no file-local enum here |
| 2 | `bool` flags | <b class="dbj_none"></b> | every one of this group's functions already returns `bool` — only the names are camelCase |
| 3 | snake_case rename | <b class="dbj_done"></b> | the table below, done; a stray cross-file comment reference in `serialize.c` (`collect_stylesheet`) was caught and fixed in the same pass |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | 5 of the 9 — `attach_text_child`, `collect_stylesheet`, `font_covers_text`, `update_title`, `collect_resources`. `update_media` turned out to have a genuine ignore call site (`restyle_page` calls it unconditionally before `match_styles`, regardless of whether the @media condition actually changed) — building with the attribute on it produced a real `-Wunused-result`, so it was left plain, same as any AADR in this series that found a legitimate ignore site. `match_styles`/`apply_styles` return `void`, nothing to discard |

## Rename list

| old | new |
|---|---|
| `attachTextChild` | `attach_text_child` |
| `collectStylesheet` | `collect_stylesheet` |
| `fontCoversText` | `font_covers_text` |
| `updateTitle` | `update_title` |
| `collectResources` | `collect_resources` |
| `blankComments` | `blank_comments` |
| `updateMedia` | `update_media` |
| `matchStyles` | `match_styles` |
| `applyStyles` | `apply_styles` |

No naming collision in this group.

---

(c) 2026 by dbj@dbj.org | MIT license
