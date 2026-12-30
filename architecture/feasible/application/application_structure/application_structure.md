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
uid: 2026-12-30-application-structure
---

# Application structure

- [Application structure](#application-structure)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Why fixed places, not a linked list](#why-fixed-places-not-a-linked-list)
  - [Roadmap](#roadmap)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

The application is one thing that owns everything open in the browser. It holds two fixed collections, tabs and pages, and knows which tab is current.

- **A tab and its page are separate.** A tab is what the user opens and closes, with its title and history. A page is the one document shown in it, and is replaced on every navigation.
- **Both collections have a fixed number of places.** The storage is taken once and never moves. Whatever refers to a tab or a page can rely on it staying where it is, and a page can be built in the background in its final place.
- **A tab knows its page by place number, not by address.** "No page yet" is then an ordinary state of a tab, not a special case.
- **Closing leaves a free place.** Nothing shifts; the next tab or page reuses it.
- **There is exactly one application.** It is ready before the program's own start-up begins, and is reached in one way only.

## Context

[Top level browser structures](../../concepts/top_level/top_level.md) sets the vocabulary: a Browser holds Tabs, each Tab holds one Page. The inherited code had neither Browser nor Page: tabs were a linked list hanging off global variables, and each tab had its document's data mixed in with its own.

## Architecture

![The application contains a row of tabs and a row of pages. Each open tab points to its own page, in any order. Each row ends with a free place.](application_structure.drawio.png)

Diagram source: [application_structure.drawio](application_structure.drawio)

**Loading.** A place for the page is reserved first, then the page is built there in the background. When it is ready, the tab is told which place it is in. If the user has moved on meanwhile, the place is freed once the background work has stopped.

**Threads.** Only the main thread opens and closes tabs and gives out places. A background load touches only the page place reserved for it.

The details live in the code: [application](../../../../include/browser/app_t.h), [tabs](../../../../include/browser/tabs.h), [pages](../../../../include/browser/page.h).

## Why fixed places, not a linked list

| | How it works | Cost |
|---|---|---|
| **A (chosen)** | a fixed row of places, freed and reused | a hard limit on open tabs; free places are skipped when walking the row |
| B (before) | separately allocated tabs, linked to each other | scattered storage, no direct access by number |

A person opens a handful of tabs, not thousands, so a limit is acceptable and skipping free places costs next to nothing.

## Roadmap

1. One application, owning the tabs. Done.
2. Pages separated from tabs, in their own collection. Done.
3. A tab gets its page when its load starts, not when it is opened. Loads are started in one step per frame, before drawing. An abandoned load keeps its page place until its background work stops, so close to the limit pages can run out before tabs do; a tab then waits for a place instead of failing. Done.
4. Bring the browser's other global state (window, search bar, menu) into the application. Its own later AADR.
5. Separate parsing a document from laying it out. Its own later AADR.

## Consequences

- The number of open tabs has a hard limit, and storage for all of them is taken up front.
- Everything that uses a tab's page must allow for there being none yet.
- A reference to a closed tab may later find another tab in the same place, so it must not be kept.

---

(c) 2026 by dbj@dbj.org | MIT license
