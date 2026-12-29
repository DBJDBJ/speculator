---
version: 0.1
author: dbj@dbj.org
description: C23 pass detail — src/html's box_layout group (layout.c)
statuses:
  - tbd
  - doing
  - done
  - none
status: done
uid: 2026-12-29-c23-src-html-box-layout
---

# box_layout — layout.c

Part of [src_html_part.md](src_html_part.md). Pipeline stage 5 (Flow):
the box-model math shared by block layout — sizes, margins, insets,
the replaced-element natural-size lookup — used by, but distinct from,
the flex and grid algorithms in
[flex_grid_layout.md](flex_grid_layout.md).

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | step | status | comment |
|---|---|---|---|
| 1 | enum underlying type | <b class="dbj_none"></b> | no file-local enum here |
| 2 | `bool` flags | <b class="dbj_none"></b> | `naturalSize`/`widthIsKnown`/`isInLine` already return `bool` — only the names are camelCase |
| 3 | snake_case rename | <b class="dbj_done"></b> | the table below, done, including the collision resolution; a stray cross-file comment reference in `src/css/style.c` (`natural_size()`) was caught and fixed in the same pass |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | every query/predicate in the table below except `layout_block`/`layout_content`/`set_pixels`/`apply_text_align`, which lay out or paint by side effect; every call site of the 13 marked already consumed the result, so none had to be walked back; `make` rebuilds with zero warnings |

## Naming collision

`NaturalSize` (the type) and `naturalSize` (the function that fills
one in) case-fold to the same identifier. Same resolution
[src_html_part.md](src_html_part.md)'s "Decision and reason" already
settled on: the type takes the `_t` suffix, the function keeps the
plain word.

```
$ grep -n "NaturalSize\|naturalSize" layout.c
213:} NaturalSize;
215:static bool naturalSize(const dom_node *tag, NaturalSize *size)
219:    *size = (NaturalSize){300, 150, 0}; /* what HTML gives to those that do not say */
224:            *size = (NaturalSize){html->img.pixelWidth, html->img.pixelHeight, 0};
230:            *size = known ? (NaturalSize){width, height, width / height} : (NaturalSize){};
254:    NaturalSize natural;
258:    else if (!naturalSize(node->tag, &natural))
269:    NaturalSize ignored;
270:    return naturalSize(node->tag, &ignored);
282:    NaturalSize natural;
286:        if (naturalSize(node->tag, &natural))
```

`NaturalSize` → `natural_size_t`; `naturalSize` → `natural_size`.

## Rename list

| old | new |
|---|---|
| `NaturalSize` (type) | `natural_size_t` |
| `tagFontSizePx` | `tag_font_size_px` |
| `containingBox` | `containing_box` |
| `containingWidth` | `containing_width` |
| `wholeBox` | `whole_box` |
| `horizontalInsets` | `horizontal_insets` |
| `verticalInsets` | `vertical_insets` |
| `widthIsKnown` | `width_is_known` |
| `numberAttr` | `number_attr` |
| `viewBoxRatio` | `view_box_ratio` |
| `naturalSize` | `natural_size` |
| `boxWidth` | `box_width` |
| `wholeHeight` | `whole_height` |
| `isInLine` | `is_in_line` |
| `leftMargin` | `left_margin` |
| `layoutContent` | `layout_content` |
| `layoutBlock` | `layout_block` |
| `setPixels` | `set_pixels` |
| `applyTextAlign` | `apply_text_align` |

---

(c) 2026 by dbj@dbj.org | MIT license
