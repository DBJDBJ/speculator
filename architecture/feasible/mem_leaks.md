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
status: doing
uid: 2026-12-25-mem-leaks
---

# Leak detection

- [Leak detection](#leak-detection)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Policy](#policy)
  - [Known false positives](#known-false-positives)
  - [Roadmap](#roadmap)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

AddressSanitizer plus UndefinedBehaviorSanitizer (ASan/UBSan), as shipped with GCC, is the
standard first check for leaks, overflows, and use-after-free in a debug build. It needs no
install, runs at normal speed, and reports at process exit with a stack trace per leak.

Valgrind is the fallback, kept for the two things ASan cannot do: inspect a binary that was
not built with `-fsanitize`, and report memory that is "still reachable" at exit (a global
still points to it, so ASan does not count it as a leak, even when nothing in [allocator_choice.md](allocator_choice.md)'s
design meant to keep it).

## Context

[allocator_choice.md](allocator_choice.md) put every `src/` allocation behind `DBJ_MALLOC`/`DBJ_FREE` and the
other `DBJ_*` macros, routed to either TLSF or an arena, inside one region obtained at
startup. That decision governs *where* memory comes from. This one governs *how its
correct release is checked* — a separate, narrower concern, decided once rather than
re-litigated per bug report.

## Policy

- Build and run with sanitizers for any change to allocation, ownership, or lifetime in
  `src/` or `corelib/mem/`, before calling the change done.
- A normal exit is required: `_exit()`, a crash, or `kill` suppresses the report, so a leak
  under a bug that also crashes will not show.
- Running under `gdb` suppresses the report too.
- Reach for Valgrind only for a binary that cannot be rebuilt with `-fsanitize`, or to see
  "still reachable" memory that ASan will not call a leak.

## Known false positives

SDL and the graphics drivers underneath it leak a little themselves, and that noise has to
be told apart from a real leak in this codebase before either gets fixed. A suppression
file kept outside the repo (machine-specific library paths, so it does not belong in
version control) filters these by library name:

```
leak:libSDL2
leak:libGL
leak:libfontconfig
leak:libdbus
```

A suppressed leak can still be one of ours — an `SDL_CreateTexture` never matched with
`SDL_DestroyTexture` shows up inside an SDL stack frame too. Run without the suppression
file occasionally to check.

## Roadmap

Not yet wired into the build: `Makefile`'s `BUILD=debug` does not pass `-fsanitize` today, so
this is a manual, by-hand check, not a repeatable one. A third `BUILD=sanitize` mode (or a
`make leakcheck` target) that adds `-fsanitize=address,undefined` to a debug build belongs
here next, so the check is one command instead of a remembered recipe.

## Consequences

- Arena mode's leak-on-purpose design (frees nothing until the arena itself is torn down,
  per [allocator_choice.md](allocator_choice.md)'s Consequences) will report as one large "still reachable" block at
  exit under either tool, not a leak — expected, not a finding.
- Until the roadmap item lands, running a check is a manual step a contributor has to know
  to take; it is not yet part of `make run` or any CI gate.

---

(c) 2026 by dbj@dbj.org | MIT license
