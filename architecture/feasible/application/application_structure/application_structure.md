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
status: done
uid: 2026-12-30-application-structure
---

# Application structure

- [Application structure](#application-structure)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Why a dynamic array, not a linked list](#why-a-dynamic-array-not-a-linked-list)
  - [Roadmap](#roadmap)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

One new struct, `app_t`, becomes the single host of what today are three free globals (`tab_head`, `tab_tail`, `current_tab`):

- `tabs` -- a `tab_array_t`: a dynamic array of `tab_t`, contiguous storage, not a linked list. `tab_t` drops its `next`/`prev` fields and gains one new one, `free`.
- `current` -- an index into `tabs`, replacing the `current_tab` pointer.

Closing a tab does not shift the array. `tab_t` gains a `free` field: closing one frees the `page_t` hanging off it (if any) and the tab's own GUI/history resources, then sets `free = true` -- the slot stays where it is, just marked unused. `tab_array_t` owns three operations: `tab_array_get_next_free()` returns a reusable slot -- the first one marked `free`, or a freshly grown one if none is -- for `add_tab()` to fill in; `tab_array_slot_free(idx)` tears down one slot's resources and marks it `free`; `tab_array_remove(idx)` is `close_tab()`'s own bookkeeping (adjusting `current`, `hovered_close_tab`, and the like) built on top of `tab_array_slot_free`. Walking "every tab" (the tab bar, `update_tab_loads`, ...) becomes an index loop that skips slots where `free` is true, not a walk that only ever sees live ones.

The one instance was meant to live as a `static` variable at file scope in `main.c`, reached elsewhere only through a pointer handed to each function that needs it. Implementing that in full means threading an `app_t*` parameter through every browser-layer function and every call site that used to read `tab_head`/`tab_tail`/`current_tab` -- `events.c`, `tab_bar.c`, `address_bar.c`, `main.c` as well as `tabs.c` itself. That is a large, separate change, so for this pass `application` stays a single ordinary `extern` global in `tabs.c` (declared in `tabs.h`), reached by name exactly as the three globals it replaces were. Full encapsulation behind a `static`-in-`main.c` instance plus threaded pointers is Roadmap item 3, not done here.

Two accessor functions replace the old `current_tab` global exactly where it was read or written: `current_tab(void)` returns `&application.tabs.items[application.current]` (or `nullptr` when `current` is `-1`), and `set_current_tab(tab_t *tab)` writes `application.current` from a `tab_t*` (or `-1` for `nullptr`). Four more replace the old `next`/`prev` walk: `first_tab()`, `last_tab()`, `next_tab(tab)`, `prev_tab(tab)`, each skipping slots where `free` is `true`.

`tab_t` is split in two. Everything that describes one loaded document -- `DOM`, `CSOM`, `media`, `fontFaces`, `stylenodes`, `LAYOUT`, `layoutAllocations`, `fontCache`, `source`, `scrollY`, `MAXHEIGHT`, the hover fields -- moves into a new `page_t`, heap-allocated once per navigation and owned by exactly one pointer: `tab_t::page`. Everything that describes the tab itself, independent of which page currently sits in it -- `state`, `load`, `pictures`, `fontFaceLoad`, the tab-bar title texture, the back/forward history stacks -- stays on `tab_t`.

## Context

[Top level browser structures](../../concepts/top_level/top_level.md) declares the vocabulary this AADR gives a concrete shape to: Browser holds a list of Tabs, each Tab holds one Page. Today's code ([tabs.h](../../../../include/browser/tabs.h)) has no Browser type at all -- the tab list is three bare `extern` globals -- and no Page type either; `tab_t` carries both the tab's own fields and the current document's fields flattened together.

This also resolves a concern raised while discussing it: splitting Page out does not mean maintaining two parallel collections. There is still exactly one collection, the `tabs` array; `page_t` is not tracked anywhere of its own -- each one is reached only through the one `tab_t` that owns it.

## Architecture

![app_t holds a contiguous array of tab_t, with no next/prev fields, and an index naming the current tab. Each tab_t owns one page_t by pointer, a separate heap allocation created per navigation.](application_structure.drawio.png)

Diagram source: [application_structure.drawio](application_structure.drawio)

```c
typedef struct
{
    page_t *page;   /* nullptr until this tab's load finishes */
    tab_state_t state;
    bool free;      /* true: an unused slot, reusable by tab_array_get_next_free() */
    /* ...tab's own GUI/loading/history fields... */
} tab_t;

typedef struct
{
    tab_t *items;   /* dynamic array: contiguous storage, holes allowed (free == true) */
    int count;      /* length filled so far, including free holes -- not the live count */
    int capacity;
} tab_array_t;

[[nodiscard]] tab_t *tab_array_get_next_free(tab_array_t *tabs);
void tab_array_slot_free(tab_array_t *tabs, int index);
void tab_array_remove(tab_array_t *tabs, int index);

typedef struct
{
    tab_array_t tabs;
    int current;    /* index into tabs; replaces current_tab */
} app_t;
```

As implemented, `tabs.items` is not grown by repeated reallocation: `tab_array_get_next_free()` lazily allocates the full `max_tabs`-slot array (`include/utils/dbj_config.h`) on first use and never moves or resizes it again, so a `tab_t*` handed out by `add_tab()` stays valid for the rest of the run -- no pointer-stability bookkeeping is needed anywhere a `tab_t*` is kept across an `add_tab()` call. `tabs.count` is the high-water mark of slots ever handed out (it only grows); `tab_array_get_next_free()` first rescans `items[0..count)` for a slot marked `free`, and only advances `count` when none is free, refusing (returning `nullptr`) once `count` reaches `max_tabs`. `tab_array_remove(tabs, index)` is the one operation callers actually use: it is a no-op if the slot is already `free`, otherwise it releases the tab's resources and marks it `free`; `close_tab()` calls it directly, and `add_tab()`'s own error paths call it to abandon a slot that failed partway through setup.

## Why a dynamic array, not a linked list

| | How it works | Cost |
|---|---|---|
| **A (chosen)** | `tab_t` stored by value in one array, closed slots marked `free` and reused, not shifted out | holes: "every tab" walks must skip `free` slots |
| B (today) | `tab_t` heap nodes linked by `next`/`prev` | two pointer fields per node; O(1) unlink, but no indexed access |

Tab counts are small -- a handful at a time, not thousands -- so option A's skip-the-holes cost on a walk is negligible, and it buys back two fields per `tab_t`, O(1) indexed access for tab-bar drawing, no shifting on close (unlike a compacting array), and better cache locality, in line with this repo's stack/contiguous-storage preference over scattered heap nodes.

## Roadmap

1. Declare `app_t`, `page_t`, and the trimmed `tab_t`. Done.
2. Migrate call sites off `tab_head`/`tab_tail`/`current_tab` and off `for (tab_t *t = ...; t; t = t->next)` iteration, onto `application` and `first_tab()`/`next_tab()`/`prev_tab()`/`last_tab()`/`current_tab()`/`set_current_tab()`. Done file by file (`tabs.c`, `tab_bar.c`, `main.c`, `address_bar.c`, `events.c`), verified by a clean rebuild after each, not assumed safe in one sweep. Done.
3. Encapsulate `application` as a `static` instance in `main.c`, threaded as a pointer to the functions that need it, replacing the plain `extern` it is today. Not done -- deferred, see [Decision and reason](#decision-and-reason).
4. Widen `app_t` to also host the browser's other scattered globals (renderer, window, search bar state, menu state) -- out of scope here, its own later AADR.
5. Decoupling DOM parsing from layout computing -- raised in the same discussion as this AADR, deliberately kept out of it; its own AADR once this one is implemented.
6. A GCC `__attribute__((constructor))`/`((destructor))` pair (already used for `semver_constructor` in `main.c`) to run startup/shutdown work outside of `main()` itself. The constructor side -- reading `speculator.ini`, config, opening the log -- is deliberately deferred to next cycle. The destructor side has a concrete first job now that `tab_array_t` exists: walk `application.tabs`, and for every slot where `free` is not already true, call `tab_array_remove` on it -- so process exit cleans up exactly like closing every tab would, without every call site that can exit the program needing to remember to do it.

## Consequences

- `tab_t` shrinks: no `next`/`prev` (gains one `bool free` in their place), no document fields.
- `page_t` is a new heap allocation per navigation, freed exactly once when its owning `tab_t::page` is replaced or the tab closes.
- Every former read of `current_tab` is now a call to `current_tab()`; every assignment to it is now a call to `set_current_tab()`; every `tab_head`/`tab_tail`/`->next`/`->prev` walk is now `first_tab()`/`next_tab()`/`prev_tab()`/`last_tab()`, each skipping slots where `free` is true.
- Closing a tab marks its slot `free` and frees its resources; it does not shift later elements, and a later `add_tab()` can reuse that same slot via `tab_array_get_next_free()` before advancing `count`.
- `application` is reached today as an ordinary `extern` global (declared in `tabs.h`), not yet the `static`-in-`main.c` instance the Decision describes -- see Roadmap item 3.

---

(c) 2026 by dbj@dbj.org | MIT license
