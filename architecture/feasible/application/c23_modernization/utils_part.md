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
uid: 2026-12-29-c23-utils-headers
---

# C23 pass, over include/utils

- [C23 pass, over include/utils](#c23-pass-over-includeutils)
  - [Roadmap](#roadmap)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

## Roadmap

Five steps. `include/utils` is five small, unrelated headers
(`dbj_browser_log.h`, `dbj_config.h`, `dbj_exe_dir.h`, `hashmap.h`,
`mouse.h`) rather than one subsystem, so there is no tagged-union-gap
step — nothing here is variant data, `DbjConfig` and the mouse globals
are flat flag/value bags same as `css_styles` was, and `hashmap.h`'s
`HashMap`/`HashEntry` are plain linked structures. But `hashmap.h` is
the one header in this pass already using
`DBJ_MAKERESULT_DECL`, so, unlike `renderer_part.md`/`browser_part.md`,
it needs the result-alias step `html_part.md`/`css_part.md` established:

1. Normalize every include guard in `include/utils` to `#pragma once`.
2. Give `hashmap.h`'s one enum an explicit underlying type if it is
   missing one, and turn the `int` fields that are really booleans
   (`DbjConfig`'s `reset_log_on_start`/`show_statusbar`/
   `script_content_parsing`/`render_images`/`render_fonts`,
   `mouse.h`'s `MouseInitialized`/`IsMouseDown`) into `bool`.
3. Add the missing snake_case result aliases for `HashMapPtrResult`
   and `HashEntryPtrResult`, matching the `dom_result`/
   `html_element_result`/`css_rules_result` precedent `html_part.md`
   step 3 and `css_part.md` step 3 established.
4. Rename every PascalCase/camelCase identifier these headers declare
   to `snake_case`, across `include/utils` and the files in `src/`
   that reference them — including `DbjConfig` itself, this
   directory's one naming collision (see this step's table comment).
5. `[[nodiscard]]` on every result/query-returning declaration where
   ignoring the return is always a bug.

Status column uses the shared markup and colours from
[dbj_statuses.md](../../../dbj_statuses.md). Every step starts `t.b.d.`;
this table, not the prose above, is the record of progress.

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | step | status | comment |
|---|---|---|---|
| 1 | `#pragma once` everywhere | <b class="dbj_done"></b> | `dbj_browser_log.h`, `dbj_config.h`, `dbj_exe_dir.h`, `hashmap.h`, `mouse.h` dropped their `#ifndef`/`#define`/`#endif` guards; `make` rebuilds clean |
| 2 | enum underlying type + `bool` flags | <b class="dbj_done"></b> | `hashmap.h`'s `HashMapErrorCode`/`hash_map_error` already had `: unsigned short` — confirmed, nothing to do there. `DbjConfig`'s `reset_log_on_start`/`show_statusbar`/`script_content_parsing`/`render_images`/`render_fonts` and `mouse.h`'s `MouseInitialized`/`IsMouseDown` are `bool` now, with their initializers (`dbj_config.c`'s struct literal, `mouse.c`'s globals) and literal assignments (`events.c`'s `IsMouseDown = 1/0`, `MouseInitialized = 1`) updated to `true`/`false` to match; the `strcmp(...) == 0` assignments already produced a boolean `int`, so those needed no change. `MouseX`/`MouseY` stayed `int` — `SDL_GetMouseState(&MouseX, &MouseY)` needs `int*`. `load_local_tests`, `speculator_arena_megabytes`, `speculator_memory_megabytes` stayed `int` — counts/sizes, not flags; `make` rebuilds clean |
| 3 | result aliases | <b class="dbj_done"></b> | `HashMapPtrResult`/`HashEntryPtrResult` kept their PascalCase `DBJ_MAKERESULT_DECL` seam names unchanged; `typedef HashMapPtrResult hash_map_ptr_result;` and `typedef HashEntryPtrResult hash_entry_ptr_result;` added next to them, same fix as `dom_result`/`html_element_result`/`css_rules_result`; `make` rebuilds clean |
| 4 | snake_case rename | <b class="dbj_done"></b> | types: `HashMap`→`hash_map`, `HashEntry`→`hash_entry`, `HashMapErrorCode`→`hash_map_error`; functions: `createHashmap`→`create_hash_map`, `hashString`→`hash_string`, `insertIntoHashmap`→`insert_into_hash_map`, `freeHashmap`→`free_hash_map`, `getFromHashmap`→`get_from_hash_map`; globals: `MouseInitialized`→`mouse_initialized`, `MouseX`→`mouse_x`, `MouseY`→`mouse_y`, `IsMouseDown`→`is_mouse_down`; constant: `semverStrSize`→`semver_str_size`. `HashMapPtr`/`HashEntryPtr` turned out to need hand-splitting rather than a blind rename: each name plays two roles in the original code — the `DBJ_MAKERESULT_DECL`/`DBJ_RESULT_OK`/`DBJ_RESULT_ERR`/`DBJ_RESULT_FATAL` seam argument (must stay the bare PascalCase token `HashMapPtr`/`HashEntryPtr`, same rule as `Name_` itself) and the actual pointer-type `typedef` target (renamed to `hash_map_ptr`/`hash_entry_ptr`, the type now passed as `DBJ_MAKERESULT_DECL`'s second argument). `DbjConfig` is this directory's one naming collision, the same shape as `browser_part.md`'s `Tab`/`tab`: case-folding `DbjConfig` lands on `dbj_config`, the name already taken by the extern global of that type. Same `_t`-suffix resolution DBJ chose there: `DbjConfig`→`dbj_config_t`, global stays `dbj_config`. The two `"calloc failed for HashMap"`/`"calloc failed for HashEntry"` debug strings were left to the blind rename rather than reverted — unlike `browser_part.md`'s `"New Tab"` UI label, these name the identifier itself, not unrelated prose, so tracking the rename is the correct outcome, confirmed by inspection rather than treated as a false positive. `HASHMAP_SIZE` (macro) and `SPECULATOR_SEMVER_STR`/`SPECULATOR_COPYRIGHT` (already `SCREAMING_SNAKE`, same category `SHOW_SETTINGS_MENU`/`TAB_UNINITIALIZED` were) stayed out of scope. `dbj_config_handler`'s `int` return/`return 1;` stayed out of scope too — `third_party/inifile/inifile.h`'s own `int (*handler)(...)` signature, not this repo's choice. 9 files repo-wide reference these identifiers, matching this document's estimate exactly; `make` rebuilds with zero warnings, binary launches without crashing |
| 5 | C23 attributes | <b class="dbj_done"></b> | `[[nodiscard]]` added to `create_hash_map`, `hash_string`, `insert_into_hash_map`, `get_from_hash_map` (`hashmap.h`) and `dbj_log_file` (`dbj_browser_log.h`); `free_hash_map` stays unmarked — `void`, nothing to discard. `dbj_exe_dir.h`'s `dbj_exe_dir`/`dbj_exe_relative_path`/`dbj_chdir_project_root` write through an out-parameter and return `void`, so none apply there; `make` rebuilds with zero warnings |

## Decision and reason

Bring `include/utils` in line with this repo's
[core coding principles](../../../../CLAUDE.md#core-coding-principles),
the same bar the other four AADRs in this series set: `#pragma once`
throughout, `bool` rather than `int` for flags, snake_case
identifiers, and the `dom_result`-style alias wherever
`DBJ_MAKERESULT_DECL` is used directly instead of through a type that
already has one.

`DbjConfig`/`dbj_config` repeats `browser_part.md`'s `Tab`/`tab_t`
naming call on a smaller scale: a type whose case-folded name is
already taken by its own instance. The same `_t` suffix applies for
the same reason — recorded here rather than argued afresh, since
`browser_part.md`'s "Decision and reason" already made the case for
this convention over a descriptive qualifier or a bare case-fold.

`hashmap.c`'s functions (`createHashmap`, `hashString`,
`insertIntoHashmap`, `freeHashmap`, `getFromHashmap`) are referenced
nowhere outside `src/utils/hashmap.c` itself — this directory's one
discovery, the same category as `renderer_part.md`'s `ImageElms`
finding and `css_part.md`'s step 4 "nothing needs a tagged union":
dead code, left in place and still modernized rather than removed,
since deleting unused code is a different, unasked-for task from a
C23 pass.

## Context

All five headers still guard with `#ifndef`/`#define`:

```
$ grep -n "#ifndef\|#pragma once" include/utils/*.h
include/utils/dbj_browser_log.h:1:#ifndef DBJ_BROWSER_LOG_H
include/utils/dbj_config.h:1:#ifndef DBJ_CONFIG_H
include/utils/dbj_exe_dir.h:1:#ifndef DBJ_EXE_DIR_H
include/utils/hashmap.h:1:#ifndef HASHMAP_H
include/utils/mouse.h:1:#ifndef MOUSE_H
```

`hashmap.c`'s functions have no caller outside their own file:

```
$ grep -rln "createHashmap\|hashString\|insertIntoHashmap\|freeHashmap\|getFromHashmap" --include="*.c" --include="*.h" src/ include/
src/utils/hashmap.c
include/utils/hashmap.h
```

The rename in step 4 is the one step that reaches outside this
directory, same structural reason as every other AADR in this series
— a small ripple this time, 9 files in `src/browser`, `src/main.c`,
`src/renderer/layout.c`, `src/utils` and `include/utils` itself:

```
$ grep -rlE "\bDbjConfig\b|\bHashEntry\b|\bHashMap\b|\bHashMapPtr\b|\bHashEntryPtr\b|\bHashMapErrorCode\b|\bcreateHashmap\b|\bhashString\b|\binsertIntoHashmap\b|\bfreeHashmap\b|\bgetFromHashmap\b|\bsemverStrSize\b|\bMouseInitialized\b|\bMouseX\b|\bMouseY\b|\bIsMouseDown\b" --include="*.c" --include="*.h" src/ include/
include/utils/dbj_config.h
include/utils/hashmap.h
include/utils/mouse.h
src/browser/events.c
src/main.c
src/renderer/layout.c
src/utils/dbj_config.c
src/utils/hashmap.c
src/utils/mouse.c
```

## Architecture

```mermaid
flowchart TB
    subgraph current["Current: inherited guard and case style"]
        HDRS["dbj_browser_log.h / dbj_config.h / dbj_exe_dir.h /\nhashmap.h / mouse.h\nifndef guards, PascalCase/camelCase,\nint flags that are really bool"]
    end

    subgraph proposed["Proposed: one style throughout"]
        ALL["every header: pragma once,\nsnake_case types, functions, globals,\nbool flags, dom_result-style aliases"]
    end

    DBJT["DbjConfig -> dbj_config_t --\nthe _t suffix, same call as Tab -> tab_t,\nglobal stays dbj_config"]

    HDRS -->|steps 1, 2, 3, 4, 5| ALL
```

## Consequences

- Step 4 touches 9 files outside `include/utils` — the smallest
  ripple in this series so far (`renderer_part.md`'s was 15,
  `browser_part.md`'s was 26), since `include/utils` is five
  independent headers, none as central as `Tab` or `ImageElms`.
- `DbjConfig` becomes `dbj_config_t`, DBJ's `_t`-suffix convention
  applied a second time, recorded here and cross-referencing
  `browser_part.md` rather than re-arguing it.
- `hashmap.h`/`hashmap.c` stay in the tree, modernized but still
  unreferenced outside themselves — the AADR records the dead-code
  finding; removing it is a separate decision, not taken here.
- `HASHMAP_SIZE`, `SPECULATOR_SEMVER_STR`, `SPECULATOR_COPYRIGHT` stay
  `SCREAMING_SNAKE`, out of scope same as every other AADR here.
- `dbj_config_handler`'s `int` return stays `int` — `third_party/`'s
  own callback contract, not this repo's to change.
- `defer` is out of scope entirely: these are header declarations; the
  function bodies that would use `defer` live in `src/utils/*.c`,
  covered by a later AADR once this one lands.

---

(c) 2026 by dbj@dbj.org | MIT license
