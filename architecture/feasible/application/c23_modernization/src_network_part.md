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
uid: 2026-12-29-c23-src-network
---

# C23 pass, over src/network and src/main.c

- [C23 pass, over src/network and src/main.c](#c23-pass-over-srcnetwork-and-srcmainc)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

## Roadmap

Smallest two pieces left in the `src/` phase, bundled into one
document since neither is big enough on its own: `src/network`'s one
file, and `src/main.c`, the repo's one free function outside any
subdirectory. Same shape as [src_css_part.md](src_css_part.md):

1. Turn the `int` locals that are really booleans into `bool`; leave
   the two genuine libcurl/SDL callback signatures (`int`-returning by
   that external API's contract) alone.
2. Enum underlying type — checked, nothing to do: no file-local enum
   exists in either file.
3. Rename every PascalCase/camelCase identifier these files declare
   to `snake_case`, confined to `network.c`/`main.c` since neither
   type nor function here is declared in a header. `Response` is this
   step's one naming collision.
4. `[[nodiscard]]` on every query/predicate where ignoring the return
   is always a bug.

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
| 1 | `bool` flags | <b class="dbj_done"></b> | `network.c`'s `fetchSite`'s and `fetch_url_sync`'s `int ok` locals converted to `bool`, `0`/`1`→`false`/`true`; `checkCancellation` stays `int` -- it is `CURLOPT_XFERINFOFUNCTION`'s progress callback, whose signature libcurl itself defines; `make` rebuilds clean |
| 2 | enum underlying type | <b class="dbj_none"></b> | no file-local enum in `network.c` or `main.c` |
| 3 | snake_case rename | <b class="dbj_done"></b> | `network.c`: `Response`→`response_t` (collision with the local variable `response` in `writeResponse`), `writeResponse`→`write_response`, `checkCancellation`→`check_cancellation`, `threadCurl`→`thread_curl`, `fetchSite`→`fetch_site`, `readLocalFile`→`read_local_file`, `readLocalFileSized`→`read_local_file_sized`; `main.c`: `drawFrame`→`draw_frame`; repo-wide grep after the rename found zero stray references |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | `fetch_site`, `read_local_file`, `read_local_file_sized` -- all three confirmed by call-site grep to be always consumed; `write_response` and `check_cancellation` stay unmarked, since neither is ever called directly by this codebase (both are invoked by libcurl itself through a function pointer) |

## Decision and reason

Bring `src/network` and `src/main.c` in line with this repo's
[core coding principles](../../../CLAUDE.md#core-coding-principles),
the same bar the rest of the `src/` phase has already set: `bool`
rather than `int` for flags, `snake_case` identifiers,
`[[nodiscard]]` wherever ignoring a result is always a bug.

Both files are small and already close to the target style --
`main.c` already uses `bool running`, `constexpr`, and the required
`char *argv[static argc + 1]` form for its own array parameter --
leaving one real naming collision (`Response`) and two external-API
callback signatures that must stay `int` as the only things this pass
has to reason about, rather than execute mechanically.

## Context

Five camelCase statics in `network.c`, one in `main.c`:

```
$ grep -oE '^static\s+[A-Za-z_][A-Za-z0-9_ *]*\s+\*?([a-zA-Z_][a-zA-Z0-9_]*)\(' src/network/network.c src/main.c \
    | sed -E 's/.*[ *]([a-zA-Z_][a-zA-Z0-9_]*)\($/\1/' | grep -E '^[a-z][a-zA-Z0-9]*[A-Z]'
checkCancellation
writeResponse
fetchSite
readLocalFile
readLocalFileSized
drawFrame
```

One file-local type, one collision:

```
$ grep -n "^typedef\|^} [A-Za-z_]*;" src/network/network.c
23:typedef struct
28:} Response;

$ grep -n "\bresponse\b" src/network/network.c
32:    Response *response = userp;
36:    if (total > SIZE_MAX - response->size - 1)
...
```

`response` (the parameter in `writeResponse`) and `response` (the
local in `fetchSite`) both already exist as lowercase identifiers in
this file, so `Response` needs the same `_t`-suffix treatment as
`Tab`, `DbjConfig`, `Track`, `Extent` and `NaturalSize` before it:
`Response`→`response_t`.

Two of the five `static` functions are external-API callbacks, not
ordinary helpers, and keep their `int` return regardless of step 1:

```
$ grep -n "CURLOPT_WRITEFUNCTION\|CURLOPT_XFERINFOFUNCTION\|SDL_CreateThread" src/network/network.c
101:    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeResponse);
105:    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, checkCancellation);
```

`writeResponse` is libcurl's `CURLOPT_WRITEFUNCTION` (must return
`size_t`, already correct) and `checkCancellation` is its
`CURLOPT_XFERINFOFUNCTION` progress callback (must return `int`,
nonzero aborts the transfer) -- neither signature is this codebase's
to change.

`main.c` has no collision risk and no file-local enum; its one
`static` function, `drawFrame`, is a plain rename.

## Architecture

```mermaid
flowchart TB
    subgraph current["Current: inherited case style"]
        FILES["network.c: camelCase statics, Response struct,\ntwo bool-in-disguise int locals\nmain.c: drawFrame"]
    end

    subgraph proposed["Proposed: one style throughout"]
        ALL["snake_case statics and types,\nbool where a flag was called for,\ntwo libcurl callbacks keep their int return"]
    end

    FILES -->|steps 1, 3, 4 -- step 2 is none| ALL
```

## Consequences

- Both renames are confined to their own files -- like every other
  AADR in this series, nothing here is declared in a header, so
  nothing ripples outward.
- One new `_t`-suffix collision (`Response`→`response_t`), bringing
  the series' running total to six (`Tab`, `DbjConfig`, `Track`,
  `Extent`, `NaturalSize`, `Response`).
- `writeResponse`/`checkCancellation` keep their `int`/`size_t`
  returns regardless of step 1, since both are libcurl callback
  signatures, not this codebase's choice.
- `defer` is already in use throughout `network.c` (`fetchSite`,
  `error_page`, `resolve_url`, `fetch_url_sync`); nothing more to add.

---

(c) 2026 by dbj@dbj.org | MIT license
