---
version: 0.1
author: dbj@dbj.org
description: C23 pass detail — src/html's flex_grid_layout group (flex_layout.c, grid_layout.c)
statuses:
  - tbd
  - doing
  - done
  - none
status: done
uid: 2026-12-29-c23-src-html-flex-grid-layout
---

# flex_grid_layout — flex_layout.c, grid_layout.c

Part of [src_html_part.md](src_html_part.md). Pipeline stage 5 (Flow):
the two CSS layout algorithms, each its own file, grouped here because
both feed the same shared box-model math in
[box_layout.md](box_layout.md) and neither is large enough alone to
need its own document.

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | step | status | comment |
|---|---|---|---|
| 1 | enum underlying type | <b class="dbj_none"></b> | no file-local enum in either file |
| 2 | `bool` flags | <b class="dbj_none"></b> | `isAuto`/`basisSize` (`flex_layout.c`) and `trackLength`/`contentMatters` (`grid_layout.c`) already return `bool`; the genuinely integer locals a first grep flagged (`first` in `placeItems`) turned out to be a grid-line index, not a flag — excluded. `spanEnd` stays `int` for the same reason — it returns a track index, not a flag |
| 3 | snake_case rename | <b class="dbj_done"></b> | the tables below, done, including the collision resolution. One exception found and kept: `grid_layout.c`'s own top-of-file comment uses `"Track"` in quotes to name the CSS Grid spec term, not the C type — reverted back to `"Track"` after the mechanical rename touched it, same category as `html_part.md`'s `"<Text: %.*s>"` and `css_part.md`'s "Styles"-as-prose exceptions |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | every query/predicate in the tables below except `layout_item`/`flex_line`/`place_line`/`place_items`/`start_tracks`/`make_room`/`size_tracks`/`layout_tracks`/`start_at`/`set_item_width`/`put_item`, which position or size by side effect — with one correction found while building: `track_length` (`grid_layout.c`) has a genuine ignore call site (`start_tracks` calls it once just for the side effect on `*length`, discarding whether the length was fixed), so it was left plain rather than marked. `layout_tracks` was never marked in the first place — `size_tracks` calls it once purely for the side effect too |

## Naming collision

`Track` (the type) and a local variable literally named `track`
case-fold to the same identifier, in `grid_layout.c`. Same resolution
[src_html_part.md](src_html_part.md)'s "Decision and reason" already
settled on: the type takes the `_t` suffix, the variable keeps its
spelling.

```
$ grep -n "Track \*track" grid_layout.c
239:            Track *track = &tracks[i];
256:            Track *track = &tracks[i];
```

`Track` → `track_t`; the local `track` is unchanged. The parameter
name `tracks` (plural, an array of them) is unaffected either way.

## Rename list

`flex_layout.c`:

| old | new |
|---|---|
| `isAuto` | `is_auto` |
| `lineEnd` | `line_end` |
| `sizeForBox` | `size_for_box` |
| `layoutItem` | `layout_item` |
| `basisSize` | `basis_size` |
| `baseWidth` | `base_width` |
| `shrinkFloor` | `shrink_floor` |
| `baseHeight` | `base_height` |
| `flexedSize` | `flexed_size` |
| `flexLine` | `flex_line` |
| `placeLine` | `place_line` |
| `lineHeight` | `line_height` |
| `layoutFlexRow` | `layout_flex_row` |
| `layoutFlexColumn` | `layout_flex_column` |

`grid_layout.c`:

| old | new |
|---|---|
| `Track` (type) | `track_t` |
| `askedSpan` | `asked_span` |
| `inTheWay` | `in_the_way` |
| `spanEnd` | `span_end` |
| `placeItems` | `place_items` |
| `trackLength` | `track_length` |
| `startTracks` | `start_tracks` |
| `makeRoom` | `make_room` |
| `contentMatters` | `content_matters` |
| `shareSize` | `share_size` |
| `sizeTracks` | `size_tracks` |
| `layoutTracks` | `layout_tracks` |
| `startAt` | `start_at` |
| `areaSize` | `area_size` |
| `ownAlign` | `own_align` |
| `setItemWidth` | `set_item_width` |
| `putItem` | `put_item` |

---

(c) 2026 by dbj@dbj.org | MIT license
