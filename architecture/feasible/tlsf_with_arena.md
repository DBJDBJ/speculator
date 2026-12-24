---
ver: 0.1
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
uid: 2026-12-24 
---

- [IMPLEMENTATION](#implementation)
  - [corelib smoke test](#corelib-smoke-test)
    - [Findings](#findings)
  - [the browser](#the-browser)
    - [Findings](#findings-1)
- [AADR Proposal](#aadr-proposal)
  - [TLSF back with Arena](#tlsf-back-with-arena)
    - [Simple Arena Allocator (C)](#simple-arena-allocator-c)
    - [Arena + TLSF](#arena--tlsf)
  - [Why This Pairs Well with TLSF](#why-this-pairs-well-with-tlsf)
  - [Notes](#notes)

> &nbsp;
>
> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
>
>
> Diagramming tool to be used: drawio
>
> &nbsp;

**CAUTION**

This is an AADR, it is meant to be decided and adopted, not shelved. If it is not `done` yet, so it has not been decided. Folder `architecture/feasible/` holds AADRs while they are weighed against requirements and against other directions before application changes. Do not implement straight from this doc while its status is `doing`; wait for it to `done` first.

# IMPLEMENTATION

1. replace ever malloc / free etc with DBJ_MALLOC / DBJ_FREE etc
2. make them use standard malloc / free / realloc
3. compile test commit push
4. code are and tlsf using that arena
5. make them macros use tlsf_malloc  /  tlsf_free etc
6. compile test comit push

- please crate new branch to implement and test this feature
- after exhaustive testing merge back to the "develop" branch

## corelib smoke test

  * Then present the findings on memory exhaustion and demands
  * in smoke test case set the number of megabytes for the arena, in the ini file

### Findings

Branch: `feature/dbj-alloc-tlsf-arena`. `corelib/dbj_alloc.h` (`DBJ_MALLOC`/`DBJ_CALLOC`/`DBJ_REALLOC`/`DBJ_FREE`/`DBJ_STRDUP`/`DBJ_STRNDUP`) now backs onto one process-wide `dbj_arena.h` block handed whole to a `dbj_pools.h` (TLSF) instance; `corelib_smoke_test.ini`'s `arena_megabytes` key (default 1) sizes it. 20 TAU suites pass, 0 warnings.

Two distinct findings, kept as two separate tests on purpose -- they answer different questions:

- **`dbj_alloc.exhaustion_and_demand_findings`** -- how much of *our own configured arena* is usable. With `arena_megabytes = 2`: **7918 x 256-byte blocks fit, 2,027,008 of 2,097,152 bytes usable (~96.7%)** -- the remaining ~3.3% is TLSF's own per-block header overhead. This tells us the efficiency of the allocator, not the machine.
- **`dbj_alloc.oom_probe_how_fast_to_exhaustion`** -- how fast *this machine* reaches real OOM, independent of our arena (plain `malloc()`, not `DBJ_MALLOC` -- our arena's own ceiling is a configured choice, not a hardware fact). Grows 64 MB chunks, touches every page (defeats Linux's lazy overcommit -- an untouched chunk costs nothing until written), keeps every chunk until the end (frees immediately would let the allocator keep reusing the same pages and never show real pressure). Capped at **80% of currently-free RAM+swap** (`/proc/meminfo`'s `MemAvailable` + `SwapFree`, read fresh at probe time), not installed RAM, because this probe runs on a machine that may be doing other work at the same time -- on an 8 GB dev box with ~4.5-4.9 GB free, it hit that cap after **~72-76 x 64 MB chunks (~4.6-4.8 GB) in 3.3-6.5s**, every run ending at the safety cap rather than a genuine allocator failure. All memory is released at the end of the test.

Caution for later re-runs: the first run (before the 80%-of-free cap was added, when it was capped at 1.5x *installed* RAM instead) measurably pushed this shared dev machine into swap (swap used rose from ~0.5 GB to ~2.9 GB) while the probe ran. The 80%-of-free cap is the fix for that -- re-confirm `free -h` looks sane after any future change to this test's cap logic.

## the browser 
  * Start from 1MB predefined arena size
    * In the ini file have the size of the increment
    * if that is set browser will start with 1MB + increment

### Findings

Not yet implemented -- the corelib smoke-test round above is proving the `DBJ_MALLOC` -> `dbj_arena.h` -> TLSF pipeline first, per the IMPLEMENTATION sequence. `src/` still uses raw libc allocation directly in 14 files (`browser/events.c`, `browser/tabs.c`, `CSS/parser.c`, `CSS/selectors.c`, `HTML/inline_layout.c`, `HTML/layout_tree.c`, `HTML/parser.c`, `HTML/serialize.c`, `HTML/tag.c`, `HTML/tokenizer.c`, `main.c`, `network/network.c`, `renderer/address_bar.c`, `renderer/renderer.c`, `utils/hashmap.c`); this section fills in once that round runs.


---

# AADR Proposal 

## TLSF back with Arena

> For clarity error checking and diagnostics are lef out

### Simple Arena Allocator (C)

A minimal bump-pointer arena to back TLSF (or anything else). Two operations: **allocate** (bump) and **reset** (rewind). No individual frees — by design.

```c
/* arena.h */
#ifndef ARENA_H
#define ARENA_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct arena_t {
    uint8_t *base;      /* start of backing memory        */
    size_t   capacity;  /* total bytes available          */
    size_t   offset;    /* current bump position          */
    size_t   high_water;/* peak offset (for stats)        */
} arena_t;

/* Initialize arena over caller-supplied memory. */
static inline void arena_init(arena_t *a, void *mem, size_t size) {
    a->base       = (uint8_t *)mem;
    a->capacity   = size;
    a->offset     = 0;
    a->high_water = 0;
}

/* Allocate `size` bytes with `align` (power of two, >= 1).
 * Returns nullptr on exhaustion. */
static inline void *arena_alloc(arena_t *a, size_t size, size_t align) {
    if (align == 0) align = 1;

    /* Align the current offset up. */
    size_t aligned = (a->offset + (align - 1)) & ~(align - 1);

    /* Overflow-safe bounds check. */
    if (aligned > a->capacity || size > a->capacity - aligned)
        return nullptr;

    void *p = a->base + aligned;
    a->offset = aligned + size;
    if (a->offset > a->high_water)
        a->high_water = a->offset;
    return p;
}

/* Rewind to the beginning. Invalidates all previous allocations. */
static inline void arena_reset(arena_t *a) {
    a->offset = 0;
}

/* Rewind to a previously saved offset (mark). */
static inline size_t arena_mark(const arena_t *a) {
    return a->offset;
}

static inline void arena_rewind(arena_t *a, size_t mark) {
    a->offset = mark;
}

/* Bytes still free. */
static inline size_t arena_remaining(const arena_t *a) {
    return a->capacity - a->offset;
}

#endif /* ARENA_H */
```

### Arena + TLSF

Synopsis.

```c
#include "arena.h"
#include "tlsf.h"

/* Static backing store, e.g. 1 MiB in .bss — no malloc needed. */
static uint8_t backing[1024 * 1024];

int main(void) {
    arena_t arena;
    arena_init(&arena, backing, sizeof backing);

    /* Reserve TLSF control + pool from the arena. */
    size_t tlsf_size = tlsf_size();          /* control struct size     */
    void  *tlsf_mem  = arena_alloc(&arena, tlsf_size, 8);
    void  *pool      = arena_alloc(&arena, 512 * 1024, 16);
    size_t pool_size = arena_remaining(&arena); /* rest goes to pool   */

    tlsf_t tlsf = tlsf_create_with_pool(tlsf_mem, tlsf_size + pool_size);
    (void)pool; /* pool is inside the same contiguous region */

    /* Now TLSF owns everything inside `backing`. */
    void *p = tlsf_malloc(tlsf, 1234);
    tlsf_free(tlsf, p);

    /* Later: bulk-reset everything by tearing TLSF down and rewinding. */
    tlsf_destroy(tlsf);
    arena_reset(&arena);
    return 0;
}
```

## Why This Pairs Well with TLSF

| Concern | Arena | TLSF |
|---|---|---|
| Individual alloc/free | ❌ | ✅ O(1) |
| Coalescing / fragmentation | ❌ | ✅ |
| Bulk reset | ✅ O(1) | ❌ |
| Needs a backing pool | — | ✅ (the arena provides it) |
| Deterministic | ✅ | ✅ |

- The arena gives TLSF a **contiguous, alignment-guaranteed** region at startup — exactly the "pool" TLSF expects.
- Between TLSF's internal recycling and the arena's one-shot `reset()`, you get a clean **two-phase lifecycle**: run the workload under TLSF, then blow it all away for the next phase. Ideal for frame-based, request-based, or test-isolation workloads.

## Notes

- **`tlsf_create_with_pool` wants one contiguous region** for control + pool. Allocate both back-to-back from the arena (as shown) so `pool_size = capacity - tlsf_size - padding` works without splitting.
- **Alignment:** TLSF's pool should be at least `alignof(max_align_t)` (typically 8/16). `arena_alloc(..., 16)` covers it.
- **No realloc for arena** — bump allocators can't grow in place safely. TLSF's `tlsf_realloc` handles that internally; you only use the arena at init time.
- **Single-threaded** — both arena and TLSF are lock-free; wrap externally if needed.
- If you want **multiple arenas feeding one TLSF** (non-contiguous pools), use `tlsf_add_pool()` per arena chunk instead of one big `create_with_pool`.