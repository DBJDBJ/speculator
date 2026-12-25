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
status: none
uid: 2026-12-24 
---

<h1 style="font-size:xxlarge;" >This AADR is abandoned by DBJs order 2926-12-25</h1>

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

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

**Caveat Emptor**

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

- Arena usable space: 7918 x 256-byte blocks fit 2,027,008 of 2,097,152 bytes (~96.7%; rest is TLSF header overhead).
- Machine OOM headroom: ~72-76 x 64MB chunks (~4.6-4.8GB) committed in 3.3-6.5s before the 80%-of-free-RAM+swap safety cap, on an 8GB box. Capped on free RAM+swap, not installed RAM, so the probe can't thrash a machine doing other work at the same time.
- 20 TAU suites pass, 0 warnings.

## the browser 
  * Start from 5MB predefined arena size
    * In the ini file have the size of the increment
    * if that is set browser will start with 5MB + increment

### Findings

- 117 raw malloc/calloc/realloc/free/strdup/strndup call sites across 14 `src/` files converted to `DBJ_*`; `SDL_strdup`/`SDL_free` call sites left untouched (SDL's own allocator). Zero raw libc allocation calls remain in `src`/`include`.
- `main.c` is the one TU with `DBJ_ALLOC_IMPLEMENTATION`; TLSF itself is compiled directly from `corelib/third_party/tlsf/tlsf.c`; `dbj_alloc_init()` runs right after `dbj_config_load()`, sized 5 MB + `speculator.ini`'s `arena_increment_megabytes` (default 0, so 5 MB today).
- Full clean rebuild: 0 warnings, 0 errors. corelib smoke test still 20/20.
- Ran with `load_local_tests = true` (auto-navigates to `pages/chapter.html`): process stays alive, no crash, zero `DBJ_ERR_LOG` lines across several runs. No GUI automation available to drive a bigger page by hand -- not a full interactive verification.

**How many tabs with a page loaded fit before the next one fails?** One arena is shared by every open tab (not per-tab), so this is really "how many pages fit in the configured arena" -- measured with a temporary, since-reverted `--stress-tabs` instrumentation in `main.c` that opens tabs serially via the real `addTab`/`navigateTab`/`startTabLoad` path and keeps every one open:

| Page | Size | 1 MB arena | 5 MB arena (shipped default) | 16 MB arena |
|---|---|---|---|---|
| `chapter.html` | 0.8 KB | 22 tabs | 113 tabs | -- |
| `default0.html` + its CSS | 6.4+3.1 KB | 4 tabs | 20 tabs | 67 tabs |
| `default2.html` | 30.8 KB | 1 tab | 7 tabs | -- |
| `default4.html` | 34.8 KB | 1 tab | 6 tabs | -- |

Scaling is roughly linear in arena size. Every failure was graceful: `tag.c`'s `createHashmap` logged `calloc failed for HashMap` and `createDOM` backed out via `freePage` instead of crashing -- the existing allocation-failure checks hold up even under exhaustion that, against libc malloc, would essentially never have happened.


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