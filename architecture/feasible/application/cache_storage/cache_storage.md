---
version: 0.8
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
uid: 2026-12-30-cache-storage
---

# Cache storage

- [Cache storage](#cache-storage)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
    - [The interface](#the-interface)
    - [How it is used](#how-it-is-used)
  - [Options weighed](#options-weighed)
  - [Roadmap](#roadmap)
  - [Result](#result)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

**The cache is a small static library, built into the browser.** The browser knows only its interface. What is behind the interface can be replaced by another library, without changing the browser's code. Nothing extra has to be installed, found or checked when the browser starts.

**The first implementation is our own: an index in SQLite, pointing to files on disk.** Each copy is one ordinary file. SQLite is in the public domain, written in C, and already packaged for Debian and Ubuntu.

**Deciding whether a copy is still good also happens inside the library.** That way a replacement can do better, and the browser never has to know the rules.

| Setting | Decision |
|---|---|
| Place | the user's own cache folder, readable by that user only |
| Size limit | 256 MB, can be changed with `cache_folders_max_size` in `speculator.ini`; 0 switches the cache off |
| When the limit is applied | when the browser closes. Copies unused the longest are dropped, until a tenth of the limit is free |
| Largest single copy | one eighth of the limit, so one huge picture cannot push out everything else |
| Emptying | "Empty Cache" in the browser's menu; the status bar shows the outcome |
| Database connection | one, shared by all threads, used by one thread at a time |

## Context

This implements [The Cache](../../logic/the_cache/the_cache.md), which says what is kept and when it may be used.

SQLite's own documentation says that above about 100 KB, separate files are read faster than contents kept inside the database. Our pictures are larger than that, so both were measured on 2026-12-30, on the development machine. The amount is that of the page in [the pictures AADR](../pictures_after_page/pictures_after_page.md#context): 42 pictures, 22 MB.

| Getting all 42 pictures | Time |
|---|---|
| Downloaded, as measured in that AADR | 5.1 s |
| Kept inside SQLite, not yet in the system's memory | 0.07 s |
| Kept as separate files, not yet in the system's memory | 0.06 s |

Either is far quicker than downloading. Files are also quicker to save: 0.1 s for all 42, against 0.2 s.

## Architecture

![The loaders use network fetch, which uses libcurl and the cache interface. Behind the interface is a library: today the one with an index in SQLite and the copies as files on disk, tomorrow possibly another one with the same interface.](cache_storage.drawio.png)

Diagram source: [cache_storage.drawio](cache_storage.drawio)

### The interface

Everything the browser can ask of a cache:

| Request | Answer |
|---|---|
| Open, with a folder and a size limit | ready, or not available |
| Find an address, for a normal visit, back or forward, or reload | no copy, still good, or may be old; with the bytes, and what to ask the site |
| Keep these bytes, with what the site said about them | kept, or refused |
| The site says it has not changed | the copy is good again |
| Prune, with the largest size allowed | done, nearly full, or failed |
| Empty | done |
| Close | done |

What makes it replaceable:

- It is plain C. Nothing of SQLite, libcurl or SDL can be seen through it.
- Each side frees only the memory it took itself.
- It can be called from any thread.
- One set of tests is written against the interface, not against SQLite. Any replacement has to pass the same tests.

### How it is used

Only network fetch knows that there is a cache. The loaders just pass on what the user did: a normal visit, back or forward, or reload. The stylesheets, pictures and fonts of a page follow the same rule as the page.

When a site sends the browser on to another address, the copy is kept under that last address only. The first one may lead elsewhere next time, so it is always asked.

The browser follows such a chain itself, one address at a time, and looks for a copy of each. That way a question about one copy never reaches another address.

The least simple case, a copy that may be old:

![A loader asks network fetch for an address. The cache has a copy that may be old, so network fetch asks the site whether it changed. If not, the copy is good again from now. If so, the new bytes replace the copy. The loader gets the bytes either way.](cache_storage_sequence.drawio.png)

Diagram source: [cache_storage_sequence.drawio](cache_storage_sequence.drawio)

The cache is not held while the site is being waited for, so a slow site does not hold up other loads.

## Options weighed

**How the cache is attached**

| | For and against |
|---|---|
| **Static library (chosen)** | Nothing to find or check at start, and still separate behind its interface. Replacing it means building the browser again |
| Shared object | Can be replaced without building again; but its place has to be managed, and it has to be checked before it is used |
| Part of the browser's own code | Nothing separate to build; but nothing stops the rest of the code from reaching into it |

**What is behind the interface**

| | For and against |
|---|---|
| **SQLite as the index, copies as separate files (chosen)** | An old and proven design, quick with large pictures, and the index stays small. The two can disagree after a crash, so each copy is checked against the index when read |
| SQLite, everything in one file | Index and copies always agree; but slower to save, and one large file that does not shrink by itself |
| Separate files only | No SQLite; but finding, limiting and crash safety would all be our own code |

**Existing open source, looked at on 2026-12-30**

| Project | What it is | Verdict |
|---|---|---|
| [MapLibre Native](https://github.com/maplibre/maplibre-native), BSD | A widely used map engine. Its download cache is SQLite: by address, with expiry and a size limit | Close to ours, but keeps the contents in the database. The code is C++ and tied to maps |
| [nitro_http](https://github.com/karnadii/nitro_http), MIT | A cache for libcurl that follows the web's caching rules | Closest match. But C++, separate files, tied to its own project, and only weeks old. Its tests are a good checklist for ours |
| [sqlite-http-cache](https://github.com/walterwanderley/sqlite-http-cache), Apache | A caching proxy on SQLite | Written in Go, and a separate program |
| [libsoup](https://libsoup.gnome.org/libsoup-3.0/), LGPL | GNOME's network library, with a cache inside | Would replace libcurl |

None can be used as it is, so the cache is our own. If a better one appears, it goes behind the same interface.

## Roadmap

1. The interface, its tests, and the library that keeps and finds copies. The browser does not use it yet. **Done.**
2. The browser uses copies that are still good and those needed by back and forward. **Done.**
3. Ask the site about copies that may be old. Reload always asks. **Done.**
4. Size limit, and emptying from the menu. **Done.**
5. Measure the same page again, first and second visit, and record it [here](#result). **Done.**

Each step is built, checked with the sanitizers, and agreed before the next.

## Result

The page from the pictures AADR, https://iceberg.dbj.org/, in the release build, measured on 2026-12-31. The times are the middle ones of 3 to 7 rounds, and include decoding the pictures.

| Visit | Page shown | All pictures in place | What went over the network |
|---|---|---|---|
| First | 0.7 s | 6.9 s | everything, 22 MB |
| Second, after closing and starting again | 0.4 s | 0.9 s | nothing |
| Back | 0.4 s | 0.8 s | nothing |
| Reload | 0.7 s | 4.0 s | 45 questions, all answered "not changed" |

- Keeping the copies does not slow down the first visit: without the cache it took 8.0 s.
- The network varies a lot. One first visit took 22 s, and one without the cache 12 s.
- This site says its files stay good for 10 minutes. A visit after that asks the same questions as a reload.
- These times are with one picture at a time. Since then [eight are fetched at a time](../pictures_after_page/pictures_after_page.md#consequences), and a reload takes 1.4 s.

## Consequences

- The browser now needs SQLite, to build and to run. It is added to the build instructions.
- SQLite takes its memory outside our own memory pool. Its share is kept small by a fixed limit.
- If the cache cannot be opened, the browser works without one and says so in the log. A damaged index is deleted and started anew.
- A copy whose file is missing, or is not of the size noted in the index, is not used. It is downloaded again.
- Two running browsers share the cache. When one has to wait too long for the other, it downloads instead.
- SQLite's faster "write-ahead" mode is not used. It has a rare fault that can damage a database written by two programs at once. SQLite fixed it in 3.51.3 and a few older releases; ours, 3.46.1, is not one of those listed.
- While the browser is open the cache can grow past the limit. It is brought back when the browser closes. If the browser crashes, that happens the next time it closes.
- Emptying the cache does not touch history or bookmarks.

---

(c) 2026 by dbj@dbj.org | MIT license
