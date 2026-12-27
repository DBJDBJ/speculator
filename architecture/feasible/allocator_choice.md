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

- [Allocator choice](#allocator-choice)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Why one executable, not two builds](#why-one-executable-not-two-builds)
  - [Roadmap](#roadmap)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio


## Decision and reason

Benefit of ARENA is speculative. In theory it is faster solution but in practice hard to measure. And more importantly nature and performance of the browser is connected to remote resources, in turn depending on network speed and quality.

The end user will have the ability to opt for the ARENA memory allocator in `speculator.ini`. The default is a TLSF pool of 5 MB. 

```bash
# speculator.ini
# if present makes speculator to use the arena mem allocator
# number is initial arena size in MB
# min is 5
# max is RAM / 2
# in case of invalid value log  the error , printf to stderr and exit
speculator_arena = 5
# if present this field makes speculator not to use TLSF mem allocator
```

The two are alternatives. Also TLSF does not run on top of the arena.

```bash
# speculator.ini
# if present sets the speculator TLSF memory pool size
# number is initial TLSF pool size in MB
# min is 5
# max is RAM / 2
# in case of invalid value log  the error , printf to stderr and exit
speculator_memory = 5
# this field is ignored if speculator_arena is present
```


## Context

[tlsf_with_arena.md](tlsf_with_arena.md) placed TLSF on top of an arena: the arena made one allocation, the whole region, and handed it to TLSF, with no further effect and no choice for the user.

This AADR replaces that arrangement with a real choice between two allocators, while keeping the rest of the earlier decision: every allocation in `src/` goes through `DBJ_MALLOC`, `DBJ_FREE` and the other `DBJ_*` macros, inside one fixed region obtained at startup.

## Architecture

![Browser code calls dbj_alloc, which uses either TLSF or ARENA, as chosen in speculator.ini. Both work inside one memory region.](allocator_choice.drawio.png)

Diagram source: [allocator_choice.drawio](allocator_choice.drawio)

The `DBJ_*` macros are a compile-time mechanism, not a runtime abstraction: there is no allocator object, function table or dispatch layer. Mechanics (what each macro expands to, the block-size header an arena needs for `DBJ_REALLOC`, the one allocator-wide lock) live as comments in `corelib/mem/dbj_alloc.h` and `dbj_alloc.c`, which this decision governs.

## Why one executable, not two builds

A macro is expanded when the browser is built, but `speculator.ini` is read when it starts. Three ways to connect the two were weighed:

| | How it works | Cost |
|---|---|---|
| **A (chosen)** | One executable; a flag set once at startup selects the allocator | one flag test per call |
| B | One build per allocator, ini picks which to run | two builds to produce and ship |
| C | One executable; `make` reads the ini and builds accordingly | a setting change needs a rebuild, so the user needs the source and a compiler |

## Roadmap

The intended successor to A is option B, built with dynamically loaded shared libraries: each allocator its own library, loaded at startup per the ini choice, still behind one browser executable, with the per-call flag test gone and a further allocator addable without rebuilding the browser. The `DBJ_*` macros hide the change from `src/` call sites. Out of scope here; needs its own AADR.

## Consequences

- No `DBJ_*` call site in `src/` changes.
- In ARENA mode memory use only grows: closing a tab or reloading a page frees nothing, so a long session can fill the region, and the user has to restart or raise the ini's size setting.
- In ARENA mode a `DBJ_REALLOC` that grows a block leaves the old copy behind, so buffers that grow repeatedly cost more than their final size.
- Pages load on their own threads, and neither allocator is thread-safe, so every call that touches allocator state takes one lock.
- The status bar and the log lines name the allocator in use, not just "arena".

---

(c) 2026 by dbj@dbj.org | MIT license
