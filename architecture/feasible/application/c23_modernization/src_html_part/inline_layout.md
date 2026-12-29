---
version: 0.1
author: dbj@dbj.org
description: C23 pass detail — src/html's inline_layout group (inline_layout.c)
statuses:
  - tbd
  - doing
  - done
  - none
status: done
uid: 2026-12-29-c23-src-html-inline-layout
---

# inline_layout — inline_layout.c

Part of [src_html_part.md](src_html_part.md). Pipeline stage 5 (Flow):
text runs and inline boxes — font loading, glyph measuring, line
breaking and baseline alignment, as distinct from the block math in
[box_layout.md](box_layout.md) and the flex/grid algorithms in
[flex_grid_layout.md](flex_grid_layout.md).

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | step | status | comment |
|---|---|---|---|
| 1 | enum underlying type | <b class="dbj_none"></b> | no file-local enum here |
| 2 | `bool` flags | <b class="dbj_none"></b> | `sameFontFamily`/`lastBaseline` already return `bool`; the two genuinely integer locals a first grep flagged (`done`, `before` in `renderSpaced`) turned out to be a loop counter and an `TTF_SizeUTF8` out-parameter, not flags — excluded |
| 3 | snake_case rename | <b class="dbj_done"></b> | the table below, done, including the collision resolution; a stray cross-file comment reference in `src/renderer/layout.c` (`text_extent()`) was caught and fixed in the same pass |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | `text_extent`, `box_extent`, `item_extent`, `look_of`, `same_font_family`, `last_baseline` — every call site already consumed the result; `make` rebuilds with zero warnings |

## Naming collision

`Extent` (the type) and a local variable literally named `extent`
case-fold to the same identifier. Same resolution
[src_html_part.md](src_html_part.md)'s "Decision and reason" already
settled on: the type takes the `_t` suffix, the variable keeps its
spelling.

```
$ grep -n "Extent extent\|typedef struct { double above, below; } Extent" inline_layout.c
279:typedef struct { double above, below; } Extent;
437:        Extent extent = itemExtent(item);
```

`Extent` → `extent_t`; the local `extent` is unchanged.

## Rename list

| old | new |
|---|---|
| `Extent` (type) | `extent_t` |
| `renderSpaced` | `render_spaced` |
| `parseText` | `parse_text` |
| `openPageFont` | `open_page_font` |
| `lookOf` | `look_of` |
| `sameFontFamily` | `same_font_family` |
| `loadText` | `load_text` |
| `textExtent` | `text_extent` |
| `lastBaseline` | `last_baseline` |
| `boxExtent` | `box_extent` |
| `itemExtent` | `item_extent` |
| `addItem` | `add_item` |
| `collectItems` | `collect_items` |
| `addLine` | `add_line` |
| `alignLine` | `align_line` |

---

(c) 2026 by dbj@dbj.org | MIT license
