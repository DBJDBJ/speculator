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
uid: 2026-12-29-c23-network-headers
---

# C23 pass, over include/network

- [C23 pass, over include/network](#c23-pass-over-includenetwork)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

## Roadmap

A gap in the series found while scoping the `src/` pass over
`src/network`: `include/network` was never given its own AADR, unlike
`include/browser`, `include/css`, `include/html`, `include/renderer`
and `include/utils`. One header, one file, same four-step shape as
[browser_part.md](browser_part.md)/[renderer_part.md](renderer_part.md):

1. Normalize the include guard in `include/network/network.h` to
   `#pragma once`.
2. Enum underlying type and `bool` flags — checked, nothing to do:
   `ResolveUrlErrorCode` already carries `: unsigned short`, and
   nothing here is an `int` flag in disguise.
3. Rename every PascalCase/camelCase identifier this header declares
   to `snake_case`, across `include/network` and the files in `src/`
   that reference them; add a `resolved_url_ptr_result` alias
   alongside the `DBJ_MAKERESULT_DECL` seam, matching `dom_node.h`'s
   `DomResult`/`dom_result` precedent.
4. `[[nodiscard]]` on every result/query-returning declaration where
   ignoring the return is always a bug.

Status column uses the shared markup and colours from
[dbj_statuses.md](../../dbj_statuses.md). Every step starts `t.b.d.`;
this table, not the prose above, is the record of progress.

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | step | status | comment |
|---|---|---|---|
| 1 | `#pragma once` | <b class="dbj_done"></b> | `network.h` dropped its `#ifndef NETWORK_H`/`#define`/`#endif` guard; `make` rebuilds clean |
| 2 | enum underlying type + `bool` flags | <b class="dbj_none"></b> | `ResolveUrlErrorCode` already has `: unsigned short`; no `int` flag exists anywhere in this header |
| 3 | snake_case rename | <b class="dbj_done"></b> | `ResolvedUrlPtr`→`resolved_url_ptr`, `ResolveUrlErrorCode`→`resolve_url_error_code`, `BinaryFetch`→`binary_fetch`; functions `networkInit`, `networkShutdown`, `networkThreadEnd`, `resolveURL`, `fetchUrlSync`, `errorPage`, `fetchUrlSyncBinary` → `snake_case`, via a word-boundary script across all 9 files; `DBJ_MAKERESULT_DECL(ResolvedUrlPtr, resolved_url_ptr)` keeps its PascalCase `Name_` seam — the script blindly renamed both arguments and had to be hand-corrected back, same category of fix the `src/css`/`src/html` passes needed for stray prose, just on a macro seam instead; the 6 `DBJ_RESULT_OK`/`DBJ_RESULT_ERR`/`DBJ_RESULT_FATAL(resolved_url_ptr, ...)` call sites in `network.c` needed the same hand-correction back to `ResolvedUrlPtr`, since that first argument feeds the macro's token-pasting, not a type name; a `resolved_url_ptr_result` alias was added and used in the header declaration; the one stray cross-file comment in `include/browser/address_resolve.h` was fixed to `resolve_url()`/`fetch_url_sync()` |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | added to `resolve_url`, `fetch_url_sync`, `error_page`, `fetch_url_sync_binary` — all four confirmed by call-site grep to be always consumed |

## Decision and reason

Bring `include/network` in line with this repo's
[core coding principles](../../../CLAUDE.md#core-coding-principles),
the same bar every other `include/` AADR in this series has already
set: `#pragma once`, `bool` rather than `int` for flags, `snake_case`
identifiers, `[[nodiscard]]` wherever ignoring a result is always a
bug.

This header is already further along than most of the others were:
its one enum already carries an explicit underlying type, and nothing
here is an `int` flag in disguise, so steps 1, 3 and 4 are this
AADR's whole scope.

## Context

`include/network/network.h` was missed by this series until now —
`list architecture/feasible/application/c23_modernization/` has no
`network_part.md` alongside `browser_part.md`, `css_part.md`,
`html_part.md`, `renderer_part.md` and `utils_part.md`, found while
scoping the `src/network` pass:

```
$ grep -n "#ifndef\|#pragma once\|typedef\|^[A-Za-z].*(" include/network/network.h
include/network/network.h:1:#ifndef NETWORK_H
include/network/network.h:10:typedef char *ResolvedUrlPtr;
include/network/network.h:13:typedef enum : unsigned short
include/network/network.h:20:void networkInit(void);
include/network/network.h:21:void networkShutdown(void);
include/network/network.h:23:void networkThreadEnd(void);
include/network/network.h:24:ResolvedUrlPtrResult resolveURL(const char *base, const char *href);
include/network/network.h:32:char *fetchUrlSync(const char *url, const atomic_bool *cancelled);
include/network/network.h:38:char *errorPage(const char *url, const char *detail);
include/network/network.h:47:typedef struct
include/network/network.h:53:BinaryFetch fetchUrlSyncBinary(const char *url, const atomic_bool *cancelled);
```

No naming collision anywhere: every planned snake_case name
(`resolved_url_ptr`, `resolve_url_error_code`, `network_init`,
`network_shutdown`, `network_thread_end`, `resolve_url`,
`fetch_url_sync`, `error_page`, `binary_fetch`,
`fetch_url_sync_binary`) is unused elsewhere in the repo:

```
$ for name in resolved_url_ptr resolve_url_error_code network_init network_shutdown \
    network_thread_end resolve_url fetch_url_sync error_page binary_fetch fetch_url_sync_binary; do
    grep -rn "\b$name\b" --include=*.c --include=*.h src include
  done
(no output)
```

The rename in step 3 is the one step that reaches outside this
directory, same structural reason as every other AADR in this series:

```
$ grep -rlE "ResolvedUrlPtr|ResolveUrlErrorCode|networkInit|networkShutdown|networkThreadEnd|resolveURL|fetchUrlSync|errorPage|BinaryFetch|fetchUrlSyncBinary" \
    --include=*.c --include=*.h src include
src/main.c
src/browser/font_faces.c
src/browser/events.c
src/browser/tabs.c
src/network/network.c
src/browser/pictures.c
src/html/parser.c
include/browser/address_resolve.h
include/network/network.h
```

Eight files outside `include/network` itself reference these names,
including one prose reference that will need a hand fix once the
rename script runs: `include/browser/address_resolve.h`'s own comment
("same convention as `resolveURL()`/`fetchUrlSync()`").

## Architecture

```mermaid
flowchart TB
    subgraph current["Current: inherited guard and case style"]
        HDR["network.h\nifndef guard, PascalCase/camelCase"]
    end

    subgraph proposed["Proposed: one style throughout"]
        ALL["network.h: pragma once,\nsnake_case types and functions"]
    end

    HDR -->|steps 1, 3, 4 -- step 2 is none| ALL
```

## Consequences

- Step 3 touches 8 files outside `include/network`, including one
  stray cross-file comment in `include/browser/address_resolve.h` to
  fix by hand after the rename script runs.
- `ResolvedUrlPtrResult`'s `DBJ_MAKERESULT_DECL` seam keeps its
  PascalCase `Name_` token; a `resolved_url_ptr_result` alias is added
  alongside it, matching `dom_node.h`'s `DomResult`/`dom_result`.
- No new `_t`-suffix naming collision — the series' running total
  stays unchanged by this AADR.
- `defer` is out of scope entirely: these are header declarations; the
  function bodies that would use `defer` live in `src/network/network.c`,
  covered by `src_network_part.md`.
- The word-boundary rename script has no way to know a
  `DBJ_MAKERESULT_DECL`/`DBJ_RESULT_OK`/`DBJ_RESULT_ERR`/
  `DBJ_RESULT_FATAL` call's first argument is the macro's `Name_`
  token-paste seam, not an ordinary use of the type: it renamed 7 such
  sites here and all had to be corrected back to `ResolvedUrlPtr` by
  hand. Any future AADR touching a type that has its own
  `DBJ_MAKERESULT_DECL` needs the same grep-and-revert pass on these
  four macros specifically, not just the usual stray-comment sweep.

---

(c) 2026 by dbj@dbj.org | MIT license
