---
version: 0.7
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
uid: 2026-12-30-application-structure
---

# Application structure

- [Application structure](#application-structure)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Why fixed places, not a linked list](#why-fixed-places-not-a-linked-list)
  - [Why event-driven, not a fixed redraw rate](#why-event-driven-not-a-fixed-redraw-rate)
  - [Roadmap](#roadmap)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

The application is one thing that owns everything open in the browser. It holds two fixed collections, tabs and pages, and knows which tab is current. Its main loop is event-driven, not run on a fixed schedule.

- **A tab and its page are separate.** A tab is what the user opens and closes, with its title and history. A page is the one document shown in it, and is replaced on every navigation.
- **Both collections have a fixed number of places.** The storage is taken once and never moves. Whatever refers to a tab or a page can rely on it staying where it is, and a page can be built in the background in its final place.
- **A tab knows its page by place number, not by address.** "No page yet" is then an ordinary state of a tab, not a special case.
- **Closing leaves a free place.** Nothing shifts; the next tab or page reuses it.
- **There is exactly one application and one tab bar**, each reached in one way only, each set up once, early, by whoever starts the program.
- **The main loop waits for something to happen**, instead of redrawing and laying out about sixty times a second whether or not anything changed. See [The main loop](#the-main-loop) below.

## Context

[Top level browser structures](../../concepts/top_level/top_level.md) sets the vocabulary: a Browser holds Tabs, each Tab holds one Page. The inherited code had neither Browser nor Page: tabs were a linked list hanging off global variables, and each tab had its document's data mixed in with its own.

Before the main loop was event-driven, it redrew, and laid out, on every one of about sixty iterations a second, whether or not anything changed. Background work — a page load, a picture, a font — was discovered by checking it on every one of those iterations, not by it announcing itself.

## Architecture

![The application contains a row of tabs and a row of pages. Each open tab points to its own page, in any order. Each row ends with a free place.](application_structure.drawio.png)

Diagram source: [application_structure.drawio](application_structure.drawio)

**Loading.** A place for the page is reserved first, then the page is built there in the background. When it is ready, the tab is told which place it is in. If the user has moved on meanwhile, the place is freed once the background work has stopped.

**Threads.** Only the main thread opens and closes tabs and gives out places. A background load touches only the page place reserved for it.

The details live in the code: [application](../../../../include/browser/app_t.h), [the tab bar](../../../../include/browser/tabbar.h), [tabs](../../../../include/browser/tabs.h), [pages](../../../../include/browser/page.h).

### The main loop

It wakes for three kinds of wake, all delivered through the one queue SDL already keeps: an input or window event (key, mouse, resize, close); a wake a background thread places on that same queue once it has made progress (a page finished loading, a picture or a font arrived); and, only while the address bar is being edited, a tab is loading, or a status-bar notice is still showing, a wake from a small timer armed for just that and disarmed the moment none of them is true any more.

A wake, whichever of the three it is, lands on the one queue. The loop sleeps until one arrives, then drains whatever else has queued up meanwhile before deciding whether to redraw — so a burst of several wakes costs one redraw, not one each. A background thread only ever places a wake on that queue; it never reaches into a tab or a page directly, the same rule the picture thread already follows.

Layout runs again only when a wake actually changed what is shown — new content, a resize, a hover moving onto or off a link, a picture taking its place. A wake that changes nothing, such as an animation tick or a stale signal, repaints at most, without laying out again. What used to make layout wasteful was never the layout step itself skipping nothing — a page already declines to lay out again when its size has not changed, and a picture or a font already only triggers it when one has actually arrived — it was being asked sixty times a second regardless. Waking only on a real reason is what makes that already-careful gating pay off.

A small working model of this shape — sleep, drain, redraw once if something is dirty, a timer that posts its own wake — lives at [event_driven_app_poc/](event_driven_app_poc), independent of Speculator's own code and built first to settle the shape before it went into `src/main.c` itself. Its own `main.c` is nothing but an entry point, reached through one function, `app_run()` — the shape `src/main.c` itself now takes too: setup, the event-driven loop, and the matching teardown (`app_leave()`) all live in [`src/browser/app.c`](../../../../src/browser/app.c), named and in one place, not inline in `main()`. Unlike the model's own `app_t`, which lives on `main()`'s stack, this document's own `app_t`/`tab_bar_t` are self-contained singletons instead (`app_instance()`/`tab_bar_instance()`, each a function-local static) — see CLAUDE.md's "Function pointers are not OOP" for why, and `include/browser/app.h`/`include/browser/app_t.h`/`include/browser/tabbar.h` for the shape itself.

## Why fixed places, not a linked list

| | How it works | Cost |
|---|---|---|
| **A (chosen)** | a fixed row of places, freed and reused | a hard limit on open tabs; free places are skipped when walking the row |
| B (before) | separately allocated tabs, linked to each other | scattered storage, no direct access by number |

A person opens a handful of tabs, not thousands, so a limit is acceptable and skipping free places costs next to nothing.

## Why event-driven, not a fixed redraw rate

| | How it works | For and against |
|---|---|---|
| **A (chosen)** | Wait on SDL's own event queue; a background thread and the animations that need one wake it by placing a wake there too | One queue, one wake path for everything; idle costs nothing |
| B | Keep the fixed-rate loop, but skip layout when nothing changed | Fixes the layout waste alone; still wakes and redraws sixty times a second for nothing |
| C | A longer fixed delay, say every tenth of a second, instead of every sixtieth | Still on a schedule, not event driven; background progress can show up to that delay late |
| D | Have each background thread wake the main thread directly, apart from SDL's queue | A second wake mechanism next to the one SDL already offers, for no benefit over reusing it |

## Roadmap

1. One application, owning the tabs. Done.
2. Pages separated from tabs, in their own collection. Done.
3. A tab gets its page when its load starts, not when it is opened. Loads are started in one step per wake of the main loop, before drawing. An abandoned load keeps its page place until its background work stops, so close to the limit pages can run out before tabs do; a tab then waits for a place instead of failing. Done.
4. The main loop is event-driven, not a fixed redraw rate. Done; DBJ's own live test of it is still pending.
5. The tab collection, and every tab operation, carved out of the application into its own `tab_bar_t`, reached its own way, not through the application. Done.
6. `main()` reduced to its own entry point: setup, the event-driven loop, and a named teardown (`app_leave()`) all moved into `app_run()`, in one place instead of inline in `main()`. Done.
7. Window and renderer carried by two bare `extern` pointers, pulled into their own `renderer_t`, reached its own way (`renderer_instance()`), not through the application. Done. The address bar's own typed text, selection, caret, textures and suggestion-dropdown state, carried the same way, pulled into their own `search_bar_t` (`search_bar_instance()`). Done. The status bar's own message/notice state, three loose file-scope statics, pulled into its own `status_bar_t` (`status_bar_instance()`), sized for a third and fourth segment without widening the type again, two wired up today. Done. Menu state still to come, its own concern, as it is named.
8. Separate parsing a document from laying it out. Its own later AADR.

## Consequences

### The structure

- The number of open tabs has a hard limit, and storage for all of them is taken up front.
- Everything that uses a tab's page must allow for there being none yet.
- A reference to a closed tab may later find another tab in the same place, so it must not be kept.

### The main loop

- Idle — nothing loading, the address bar not being edited, no notice showing, no input — the process does no work at all, instead of waking and redrawing sixty times a second.
- A page finishing, or a picture or a font arriving, is shown as soon as it happens rather than up to a sixtieth of a second late; in practice no visible difference, since that was already under the eye's notice.
- Anything that changes what is on screen must say so through this same wake, or it will never be drawn — no new work may assume a redraw is coming on its own.

---

(c) 2026 by dbj@dbj.org | MIT license
