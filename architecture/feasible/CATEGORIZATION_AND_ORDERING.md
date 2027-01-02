---
version: 0.9
author: dbj@dbj.org
description: "Ordering by importance and high, medium low grouping"
statuses:
# tbd == To Be Decided
  - tbd
  - doing
  - done
# "not started", or "skip it for now"
  - none
# This list
status: doing
uid: 2026-12-30-aadr-categorization-and-ordering
---

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

# What are we doing here

Making  **Speculus&trade;** , a browser that does not get in a way. It has to work and it has make users want to use it for fast and easy uncluttered www browsing experience.

# Tasks Ordering 

## By importance and high, medium, low grouping



## **1. High: users feel it on every page**

| | Issue | Status | State |
|---|---|---|---|
| 1.1 | No cache | <b class="dbj_done"></b> | a second visit to iceberg.dbj.org takes 0.9 s instead of 6.9 s<br>[The Cache, LADR](logic/the_cache/the_cache.md)<br>[Cache storage, AADR](application/cache_storage/cache_storage.md)<br>[The Cache Issue](#the-cache-issue) |
| 1.2 | Downloads aren't compressed (we never ask the server for it), and no time limit is set for a server that stops answering | <b class="dbj_done"></b> | the page politika.rs is 36 KB on the way instead of 325 KB; given up after 10 s without a connection, or about 30 s of silence |

## **2. Medium: the program's structure**

| | Issue | Status | State |
|---|---|---|---|
| 2.1 | Event-driven loop instead of 60 redraws a second | <b class="dbj_done"></b> | built; the live-test wait no longer applies (DBJ)<br>[Application structure, AADR](application/application_structure/application_structure.md#the-main-loop) |
| 2.2 | Layout runs while drawing | <b class="dbj_done"></b> | `page->fit()` moved from `render_page()` into `draw_frame()` (src/browser/app.c), right after `update_window_size()`, same readiness guard as before -- layout now finishes before any drawing starts<br>[Application structure, AADR](application/application_structure/application_structure.md#the-main-loop)<br>[Zoom is the real test](logic/zoom_is_real_test.md) |
| 2.3 | Layout rethink | <b class="dbj_doing"></b> | step 1 (Behavior declared on LayoutNode) done; steps 2-3 tbd<br>[Layout rethink](logic/layout-rethink/layout_rethink.md)<br>[Layout behavior](application/layout_behavior/layout_behavior.md) |
| 2.4 | Text is measured by drawing it | <b class="dbj_tbd"></b> | measure its cost first; needs its own AADR<br>[Zoom is the real test](logic/zoom_is_real_test.md) |
| 2.5 | Painting still computes from CSS | <b class="dbj_tbd"></b> | needs its own AADR<br>[Zoom is the real test](logic/zoom_is_real_test.md) |
| 2.6 | Page size and screen size are one thing | <b class="dbj_tbd"></b> | needs its own AADR<br>[Zoom is the real test](logic/zoom_is_real_test.md) |
| 2.7 | Zoom in / zoom out | <b class="dbj_tbd"></b> | the acceptance test for 2.2 and 2.4 to 2.6; moved from 3.7<br>[Zoom is the real test](logic/zoom_is_real_test.md) |

## **3. Low: useful, can wait**

| | Issue | Status | State |
|---|---|---|---|
| 3.1 | Text moves when a picture arrives above it | <b class="dbj_none"></b> | accepted for now in the pictures AADR<br>[Showing a page before its pictures arrive](application/pictures_after_page/pictures_after_page.md) |
| 3.2 | One-command leak check | <b class="dbj_tbd"></b> | on the leak detection AADR's roadmap<br>[Leak detection](application/memory/mem_leaks.md) |
| 3.3 | Missing HTML: real tables, italics, list bullets, entities such as `&copy;` | <b class="dbj_doing"></b> | tracked in two tables<br>[Supported markup](application/supported_markup/supported_markup.md)<br>[Supported HTML entities](application/entity_decoding/entity_decoding.md) |
| 3.4 | Window, search bar and menu state moved into the application | <b class="dbj_doing"></b> | window/renderer and search bar done, as `renderer_t`/`search_bar_t`; menu next<br>[Application structure](application/application_structure/application_structure.md#roadmap) |
| 3.5 | Broken links in the architecture docs, and old document paths in code comments | <b class="dbj_tbd"></b> | small fix: files moved to `memory/`, and folders renamed to lowercase |
| 3.6 | Pictures are fetched, and asked about, one at a time | <b class="dbj_done"></b> | now eight at a time: all of politika.rs in about 5 s instead of 14 to 19 s<br>[Showing a page before its pictures arrive](application/pictures_after_page/pictures_after_page.md) |
| 3.7 | Page context menu: add Page to Image | <b class="dbj_tbd"></b> | "View Source" is dropped; zoom moved to 2.7; needs its own AADR (image format and destination) |
| 3.8 | The window stutters while it is being resized by dragging | <b class="dbj_tbd"></b> | not before HTML rendering is finished (DBJ); likely cause is the geometry recomputed on every size change, plus painting -- not 2.4 |


## The Cache Issue

Solved on 2026-12-31. This is how it was before:

There is none. Nothing downloaded is kept, so Back, Forward, Reload, or opening the same page in a second tab downloads everything again. Back even throws away the finished page first. On iceberg.dbj.org that means 22 MB of pictures each time.

**Why the cache comes first:** it saves the most waiting, and it doesn't depend on the event-driven loop. That loop mainly saves processor time; pages won't load faster.

**The main cache question is where to keep it.** Our whole memory pool is 64 MB, and that one page would take 22 MB of it. So I lean towards keeping downloads on disk, with a size limit. The AADR would settle that, plus when a stored copy is too old and what Reload does.

## No Drifting

To stop the drifting, we work on one item at a time, and anything new goes into this list instead of being started.

