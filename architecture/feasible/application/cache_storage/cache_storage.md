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
status: doing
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
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

**The cache is a separate shared object (SO).** The browser knows only its interface. What is behind the interface can be replaced by another SO, without changing or rebuilding the browser.

**The first implementation keeps everything in one SQLite database file.** SQLite is in the public domain, written in C, and already packaged for Debian and Ubuntu. It gives us finding by address, complete-or-absent writes and safe use from several threads, so none of that has to be written here.

**Deciding whether a copy is still good also happens inside the SO.** That way a replacement can do better, and the browser never has to know the rules.

| Setting | Decision |
|---|---|
| Place | the user's own cache folder, readable by that user only |
| Size limit | 256 MB, can be changed in `speculator.ini`; 0 switches the cache off |
| Largest single copy | one eighth of the limit, so one huge picture cannot push out everything else |
| Emptying | an entry in the browser's menu |
| Which SO | named in `speculator.ini`, loaded when the browser starts, only from the folder the browser is in |
| Database connection | one, shared by all threads, used by one thread at a time |

## Context

This implements [The Cache](../../logic/the_cache/the_cache.md), which says what is kept and when it may be used.

SQLite's own documentation says that above about 100 KB, separate files are read faster. Our pictures are larger than that, so it was measured on 2026-12-30, on the development machine. The amount is that of the page in [the pictures AADR](../pictures_after_page/pictures_after_page.md#context): 42 pictures, 22 MB.

| Getting all 42 pictures | Time |
|---|---|
| Downloaded, as measured in that AADR | 5.1 s |
| From SQLite, not yet in the system's memory | 0.07 s |
| From separate files, not yet in the system's memory | 0.06 s |

Files win by an amount nobody can see. Saving all 42 into SQLite took 0.2 s, spread over the download and off the main thread.

## Architecture

![The loaders use network fetch, which uses libcurl and the cache interface. Behind the interface is a shared object: today the one that uses SQLite, tomorrow possibly another one with the same interface.](cache_storage.drawio.png)

Diagram source: [cache_storage.drawio](cache_storage.drawio)

### The interface

Everything the browser can ask of a cache:

| Request | Answer |
|---|---|
| Open, with a folder and a size limit | ready, or not available |
| Find an address, for a normal visit, back or forward, or reload | no copy, still good, or may be old; with the bytes, and what to ask the site |
| Keep these bytes, with what the site said about them | kept, or refused |
| The site says it has not changed | the copy is good again |
| Empty | done |
| Close | done |

What makes it replaceable:

- It is plain C. Nothing of SQLite, libcurl or SDL can be seen through it.
- Each side frees only the memory it took itself.
- It carries a version number. An SO with another version is not used.
- It can be called from any thread.
- One set of tests is written against the interface, not against SQLite. Any replacement has to pass the same tests.

### How it is used

Only network fetch knows that there is a cache. The loaders just pass on what the user did: a normal visit, back or forward, or reload.

The least simple case, a copy that may be old:

![A loader asks network fetch for an address. The cache has a copy that may be old, so network fetch asks the site whether it changed. If not, the copy is good again from now. If so, the new bytes replace the copy. The loader gets the bytes either way.](cache_storage_sequence.drawio.png)

Diagram source: [cache_storage_sequence.drawio](cache_storage_sequence.drawio)

The cache is not held while the site is being waited for, so a slow site does not hold up other loads.

## Options weighed

**How the cache is attached**

| | For and against |
|---|---|
| **SO loaded when the browser starts (chosen)** | Can be replaced or left out without rebuilding; only the SO needs SQLite. The browser has to check what it loads |
| SO linked when the browser is built | Simpler; but the browser does not start if the SO is missing |
| Part of the browser | Simplest; but nothing stops the rest of the code from reaching into it |

**What is behind the interface**

| | For and against |
|---|---|
| **SQLite, everything in one file (chosen)** | Least code to write and maintain |
| SQLite as the index, pictures as separate files | Slightly faster; but the two can disagree after a crash |
| Separate files only | No SQLite; but finding, limiting and crash safety would all be our own code |

**Existing open source, looked at on 2026-12-30**

| Project | What it is | Verdict |
|---|---|---|
| [MapLibre Native](https://github.com/maplibre/maplibre-native), BSD | A widely used map engine. Its download cache is SQLite: by address, with expiry and a size limit | Same design as ours, so the design is proven. The code is C++ and tied to maps. Use as a model |
| [nitro_http](https://github.com/karnadii/nitro_http), MIT | A cache for libcurl that follows the web's caching rules | Closest match. But C++, separate files, tied to its own project, and only weeks old. Its tests are a good checklist for ours |
| [sqlite-http-cache](https://github.com/walterwanderley/sqlite-http-cache), Apache | A caching proxy on SQLite | Written in Go, and a separate program |
| [libsoup](https://libsoup.gnome.org/libsoup-3.0/), LGPL | GNOME's network library, with a cache inside | Would replace libcurl |

None can be used as it is. What is left to write is the interface, and the rules for how long a copy is good. If a better one appears, it goes behind the same interface.

## Roadmap

1. The interface, its tests, and the SQLite SO that keeps and finds copies. The browser does not use it yet.
2. The browser loads the SO, and uses copies that are still good and those needed by back and forward.
3. Ask the site about copies that may be old. Reload always asks.
4. Size limit, and emptying from the menu.
5. Measure the same page again, first and second visit, and record it here.

Each step is built, checked with the sanitizers, and agreed before the next.

## Consequences

- The browser itself does not depend on SQLite, only the SO does. SQLite is added to the build instructions.
- An SO runs with all the rights of the browser. That is why it is loaded only from the browser's own folder.
- SQLite takes its memory outside our own memory pool. Its share is kept small by a fixed limit.
- If the SO is missing, has another version, or cannot open its database, the browser works without a cache and says so in the log. A damaged file is deleted and started anew.
- Two running browsers share the file. When one has to wait too long for the other, it downloads instead.
- SQLite's faster "write-ahead" mode is not used. It has a rare fault that can damage a database written by two programs at once. SQLite fixed it in 3.51.3 and a few older releases; ours, 3.46.1, is not one of those listed.
- Emptying the cache does not touch history or bookmarks.

---

(c) 2026 by dbj@dbj.org | MIT license
