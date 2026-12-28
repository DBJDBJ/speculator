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
status: tbd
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

**One picture thread per tab** fetches and decodes the pictures, one after another in page order, over one kept-open connection. It starts when the page is shown.

**Only the main thread touches a shown page.** The picture thread gets its own copy of the list of addresses and hands back decoded pictures. It never reads or changes the DOM or the layout tree, so neither needs a lock. Only the hand-over does.

**Room for a picture that has not arrived:**

- If the page gives both width and height, in CSS or in attributes, that room is kept free from the start.
- Otherwise it takes no room, as in Firefox, and the page moves down when it arrives.
- Nothing is drawn in its place. The grey frame is only for a picture that could not be loaded.

**Layout runs at most once per frame**, however many pictures arrived since the last one.

**Leaving, reloading or closing the page** cancels its pictures too. Any that still arrive are thrown away.

The tab keeps its loading mark until the last picture is in. The "taking longer than usual" message is only for the page itself. With `render_images` off, no picture thread is started.

## Context

Today one thread per tab does everything up to the first layout, pictures included, and the window stays blank until it is done. The page's HTML is a small part of that wait. For https://iceberg.dbj.org/, measured on 2026-12-28:

| What | Size | Time |
|---|---|---|
| The HTML | 30 KB | 0.4 s |
| Its 42 different pictures, one connection | 22 MB | 5.1 s |

Decoding the pictures comes on top of that.

In [the pipeline](../the_pipeline/the_pipeline.md#rules), stage 1 fetches all linked resources before stage 3 starts. This decision keeps that rule for stylesheets and drops it for pictures.

## Architecture

```mermaid
sequenceDiagram
    participant Page as Page thread
    participant Main as Main thread
    participant Pictures as Picture thread
    Page->>Page: stages 1 to 5, without pictures
    Page->>Main: finished page
    Main->>Main: stage 6, page is visible
    Main->>Pictures: list of picture addresses
    loop every picture, in page order
        Pictures->>Pictures: fetch and decode
        Pictures->>Main: decoded picture, or failure
        Main->>Main: stages 5 and 6 again
    end
```

An arriving picture changes one box's size, not which boxes there are. So the layout tree stays, and only flow (stage 5) and paint (stage 6) run again, as they do when the window is resized.

## Options weighed

| | How it works | For and against |
|---|---|---|
| **A (chosen)** | One picture thread per tab, one picture at a time | Little to build on what is there; the page shows at once |
| B | Several pictures at a time | The 42 pictures above took 3.8 s with six at a time, against 5.1 s. Not worth the extra code now, and can be added later without changing the rest |
| C | Fetch only the pictures that are in view | Least to download, but every scroll can start new fetches. Could follow A |
| D | Keep waiting, but fetch faster | Simplest, but a page with many pictures still starts blank |

## Consequences

- Text can move while it is being read, when a picture above it arrives without a known size. Firefox corrects the scroll position for this; here that is left for later.
- A page with many pictures is laid out many times while loading. If that turns out to be slow on large pages, several pictures can share one layout.
- The rule in [the pipeline](../the_pipeline/the_pipeline.md#rules) about linked resources has to be reworded once this is built.
- Stylesheets are still waited for: without them the page would show unstyled, then jump.
- Pictures a stylesheet asks for, such as `background-image`, are not loaded today, and this does not change that.

---

(c) 2026 by dbj@dbj.org | MIT license
