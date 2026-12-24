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
uid: 2026-12-24-allocator-choice
---

# Allocator choice

- [Decision](#decision)
- [Context](#context)
- [Architecture](#architecture)
- [Behaviour](#behaviour)
- [Configuration](#configuration)
- [Code shape](#code-shape)
- [How the ini choice takes effect](#how-the-ini-choice-takes-effect)
- [Roadmap](#roadmap)
- [Consequences](#consequences)
- [Implementation steps](#implementation-steps)
- [Done when](#done-when)

## Decision

The end user chooses the browser's memory allocator in `speculator.ini`: **TLSF** or **ARENA**. The choice is read once at startup, so a change applies on the next run. The default is a TLSF pool of 5 MB. To be changed as needed of course.

The two are alternatives. TLSF does not run on top of the arena.

## Context

[tlsf_with_arena.md](tlsf_with_arena.md) placed TLSF on top of an arena. In that design the arena makes one allocation, the whole region, and hands it to TLSF. It has no further effect, and the user has no choice to make.

This AADR replaces that arrangement. It keeps the rest of the earlier decision: every allocation in `src/` goes through `DBJ_MALLOC`, `DBJ_FREE` and the other `DBJ_*` macros, inside one fixed region obtained at startup.

## Architecture

![Browser code calls dbj_alloc, which uses either TLSF or ARENA, as chosen in speculator.ini. Both work inside one memory region.](allocator_choice.drawio.png)

Diagram source: [allocator_choice.drawio](allocator_choice.drawio)

## Behaviour

| | TLSF (default) | ARENA |
|---|---|---|
| Built on | `corelib/third_party/tlsf`, used directly | `corelib/mem/dbj_arena.h` |
| `DBJ_MALLOC` | takes a free block from the pool | moves the arena offset forward |
| `DBJ_FREE` | returns the block to the pool for reuse | does nothing |
| `DBJ_REALLOC` | `tlsf_realloc` | when growing, allocates a new block and copies the data |
| Memory becomes reusable | on each free | never during the run |
| Region returned to the OS | at exit | at exit |
| When full | returns `nullptr` | returns `nullptr` |

An arena does not know the size of a block it handed out, but `DBJ_REALLOC` needs it for the copy. The ARENA implementation therefore stores the size in a small header in front of each block.

## Configuration

```ini
# added to the 5 MB base, for either allocator
arena_increment_megabytes = 0
# memory mechanism
# default is a TLSF pool of 5 MB
# unless the next line is present, without the leading #
# arena_memory_mechanism = true
```

| `arena_memory_mechanism` | Allocator on the next run |
|---|---|
| missing or commented out | TLSF |
| `true` | ARENA |
| any other value | TLSF |

This is how `dbj_config` already reads its other true/false settings.

`arena_increment_megabytes` keeps its name, so existing ini files stay valid.

## Code shape

| File | Holds |
|---|---|
| `corelib/mem/dbj_alloc.h` | the `DBJ_*` macros, with a TLSF and an ARENA implementation |
| `corelib/mem/dbj_alloc.c` | initialization and construction only: obtain the region, set up the chosen allocator, release the region at exit |

The `DBJ_*` macros are a compile-time mechanism, not a runtime abstraction. A call site expands directly to the TLSF and ARENA implementations, and a flag selects between them. There is no allocator object, function table or dispatch layer in between.

`DBJ_ALLOC_IMPLEMENTATION` is removed.

## How the ini choice takes effect

A macro is expanded when the browser is built, but `speculator.ini` is read when it starts. The options for connecting the two were:

| | How it works | Cost |
|---|---|---|
| **A (chosen for now)** | One executable. Each macro expands to both direct calls, and a flag set once at startup selects one. | One test of a flag per call |
| B | One build per macro implementation. The ini decides at startup which one is used. | Two builds to produce and ship |
| C | One executable. `make` reads the ini and builds with the matching macros. | Changing the setting needs a rebuild, so the user needs the source and a compiler |

`dbj_alloc.c` sets the flag during initialization, before the first allocation. It never changes during a run.

## Roadmap

The intended successor to A is option B, built with dynamically loaded shared libraries (`.so`):

- Each allocator is its own shared library, for example `libdbj_alloc_tlsf.so` and `libdbj_alloc_arena.so`. Both export the same functions.
- At startup the browser reads `speculator.ini` and loads only the chosen library.
- There is still one browser executable. Only the allocator is built twice, and the flag test per call goes away.
- A further allocator can be added as another library, without rebuilding the browser.

The `DBJ_*` macros hide the change, so call sites in `src/` stay as they are. This step is outside the scope of this AADR and needs its own.

## Consequences

- No `DBJ_*` call site in `src/` changes.
- In ARENA mode memory use only grows. Closing a tab or reloading a page frees nothing, so a long session can fill the region. The user then has to restart, or raise `arena_increment_megabytes`.
- In ARENA mode every `DBJ_REALLOC` that moves a block leaves the old copy behind, so buffers that grow repeatedly cost more than their final size.
- Pages load on their own threads, and neither allocator is thread-safe. Every call that touches allocator state holds one mutex, which lives in `dbj_alloc.c`.
- The status bar and the log lines say "arena" today. They must name the allocator in use.

## Implementation steps

1. Put the TLSF and ARENA macro implementations in `dbj_alloc.h`, and initialization in `dbj_alloc.c`, compiled as its own object in both Makefiles. TLSF gets the region directly, without the arena.
2. Read `arena_memory_mechanism` in `dbj_config`, and pass it from `main.c` to `dbj_alloc_init`, which sets the flag.
3. Name the active allocator in the status bar and log lines.
4. Run the `dbj_alloc` smoke tests against both allocators.

## Done when

- The browser and the corelib smoke test build without warnings.
- The smoke tests pass for both allocators, and show that freed memory is reused in TLSF mode and not in ARENA mode.
- The browser loads `pages/chapter.html` with `arena_memory_mechanism` missing, set to `true`, and set to `false`.

---

(c) 2026 by dbj@dbj.org | MIT license
