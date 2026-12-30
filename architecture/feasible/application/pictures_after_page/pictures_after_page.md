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
status: done
uid: 2026-12-28-pictures-after-page
---

# Showing a page before its pictures arrive

- [Decision and reason](#decision-and-reason)
- [Context](#context)
- [Architecture](#architecture)
- [Options weighed](#options-weighed)
- [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html

## Decision and reason

**A page is shown as soon as its HTML and stylesheets are in.** It does not wait for pictures. Each picture appears when it arrives.

**One picture thread per tab** fetches and decodes the pictures. libcurl gets up to eight of them at the same time within that one thread, over one shared connection where the site allows it. They are begun in page order and appear in the order they arrive. The thread starts when the page is shown.

**Only the main thread touches a shown page.** The picture thread gets its own copy of the list of addresses and hands back decoded pictures. It never reads or changes the DOM or the layout tree, so neither needs a lock. Only the hand-over does.

**Room for a picture that has not arrived:**

- If the page gives both width and height, in CSS or in attributes, that room is kept free from the start.
- Otherwise it takes no room, as in Firefox, and the page moves down when it arrives.
- Nothing is drawn in its place. The grey frame is only for a picture that could not be loaded.

**Layout runs at most once per frame**, however many pictures arrived since the last one.

**Leaving, reloading or closing the page** cancels its pictures too. Any that still arrive are thrown away.

The tab keeps its loading mark until the last picture is in. The "taking longer than usual" message is only for the page itself. With `render_images` off, no picture thread is started.

## Context

Before this, one thread per tab did everything up to the first layout, pictures included, and the window stayed blank until it was done. The page's HTML is a small part of that wait. For https://iceberg.dbj.org/, measured on 2026-12-28:

| What | Size | Time |
|---|---|---|
| The HTML | 30 KB | 0.4 s |
| Its 42 different pictures, one connection | 22 MB | 5.1 s |

Decoding the pictures comes on top of that.

In [the pipeline](../../logic/the_pipeline/the_pipeline.md#rules), stage 1 fetched all linked resources before stage 3 started. This decision keeps that rule for stylesheets and drops it for pictures; the rules there now say so.

## Architecture

![The page thread does stages 1 to 5 without pictures and hands the finished page to the main thread, which paints it. The main thread then gives the picture thread the addresses. For every picture, the picture thread fetches and decodes it and hands it back, and the main thread runs stages 5 and 6 again.](pictures_after_page_sequence.drawio.png)

Diagram source: [pictures_after_page_sequence.drawio](pictures_after_page_sequence.drawio)

An arriving picture changes one box's size, not which boxes there are. So the layout tree stays, and only flow (stage 5) and paint (stage 6) run again, as they do when the window is resized.

## Options weighed

| | How it works | For and against |
|---|---|---|
| A (chosen at first) | One picture thread per tab, one picture at a time | Little to build on what is there; the page shows at once |
| **B (chosen on 2026-12-31)** | Still one thread, several pictures at a time | Added once the cache was there: asking a site about many old copies, one after another, took longer than anything else. Eight at a time; sixteen was no faster and used more memory |
| C | Fetch only the pictures that are in view | Least to download, but every scroll can start new fetches. Could follow A |
| D | Keep waiting, but fetch faster | Simplest, but a page with many pictures still starts blank |

## Consequences

- With eight at a time instead of one, https://iceberg.dbj.org/ is complete in about 4 s instead of 6 to 7 on a first visit, and in 1.4 s instead of 3.4 when only asking whether its pictures changed.
- A picture used twice on a page is downloaded once: the second one waits for the first.
- Text can move while it is being read, when a picture above it arrives without a known size. Firefox corrects the scroll position for this; here that is left for later.
- A page with many pictures is laid out many times while loading. If that turns out to be slow on large pages, several pictures can share one layout.
- Stylesheets are still waited for: without them the page would show unstyled, then jump.
- Pictures a stylesheet asks for, such as `background-image`, are not loaded today, and this does not change that.

---

(c) 2026 by dbj@dbj.org | MIT license
