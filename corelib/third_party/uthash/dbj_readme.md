---
version: 0.1
---

# uthash, as vendored here

`uthash.h` (Troy D. Hanson, BSD license, `UTHASH_VERSION 2.4.0`) is a
single, standalone header: an intrusive hash table implemented entirely
as macros over a struct field the caller adds to their own type. Nothing
to build, nothing to link — `#include` it and go.

It is **not wired into anything yet**. Per DBJ: smoke test it on its
own first, decide what it needs overridden, *then* reach for it where
`dbj_hashmap/` used to be (removed — see
[[dbj_hashmap_to_uthash]] in project memory, or just `git log` on this
repo for the removal commit).

## DBJ's stated requirements, before it's used anywhere

1. DBJ logging, not whatever uthash does by default.
2. No `exit(-1)` called from inside it.

## What's actually in the header, against those two

### The `exit(-1)` is real, and unconditional

`uthash_fatal(msg)` defaults to `exit(-1)` (`uthash.h:120`). It fires
from `HASH_RECORD_OOM(oomed)` (`uthash.h:123`) on every allocation
failure, in **every** macro that can grow the table — `HASH_ADD*`,
`HASH_MAKE_TABLE`, the bloom-filter setup — and it fires in release
builds exactly as in debug builds. There is no `NDEBUG` gate here, unlike
this repo's own `DBJ_FATAL_LOG` (`dbj_log.h`), which only calls `exit(1)`
in debug builds and just logs in release. uthash's default is stricter
than anything else in this codebase: one failed `malloc` anywhere in a
hash table and the whole process is gone, silently, with no DBJ log line
at all.

### The escape hatch, and its catch

Defining `HASH_NONFATAL_OOM 1` before including the header switches the
OOM path: `HASH_RECORD_OOM` no longer calls `uthash_fatal`, it just sets
a local `oomed` flag and calls `uthash_nonfatal_oom(obj)` — a hook,
a no-op by default, meant to be redefined. It fires at every real
OOM site (confirmed at four call sites in `uthash.h`: the two inside
`HASH_ADD_KEYPTR_BYHASHVALUE`, and two more inside the sort/select
macros). Redefining it to call `DBJ_WARN_LOG` or `DBJ_ERR_LOG`
(`dbj_log.h`) is the plug point for requirement 1, and it removes the
`exit(-1)` entirely for requirement 2.

The catch: that `oomed` flag is local to the `do { ... } while (0)`
block inside each macro. `HASH_ADD`, `HASH_ADD_STR`, and friends never
hand it back to the caller — they just quietly skip the add and return.
So `HASH_NONFATAL_OOM=1` plus a logging `uthash_nonfatal_oom` buys "it's
logged, the process didn't die, the item silently wasn't added" — not
"the caller can tell the add failed." If DBJ wants the caller itself to
see the failure, that needs either the lower-level
`HASH_ADD_KEYPTR_BYHASHVALUE_INORDER`-style macros (still no caller-facing
return value, just different internals), or a thin wrapper at each call
site that checks the table afterward (`HASH_COUNT` before/after, or a
`HASH_FIND` to confirm the item landed). Worth deciding *before* wiring
this in anywhere, not after.

### Other hooks worth knowing about, not yet acted on

- `uthash_malloc(sz)` / `uthash_free(ptr,sz)` default to plain
  `malloc`/`free`. Both are simple `#ifndef`-guarded macros, straightforward
  to redirect to this repo's `DBJ_MALLOC`/`DBJ_FREE` (`corelib/mem/dbj_alloc.h`)
  so uthash draws from the same TLSF heap as everything else instead of
  a second allocator. `DBJ_FREE(ptr_)` takes one argument; uthash's
  `uthash_free(ptr,sz)` passes two — `#define uthash_free(ptr,sz) DBJ_FREE(ptr)`
  just ignores `sz`, which is fine, `DBJ_FREE` doesn't need it.
- `uthash_noexpand_fyi(tbl)` / `uthash_expand_fyi(tbl)` are no-ops
  explicitly documented in the header as "can be defined to log" bucket
  resize events — a second, unrelated logging hook if DBJ wants
  visibility into table growth, not just OOM.
- `uthash_bzero`/`uthash_strlen` also exist as override points but have
  no reason to change (`memset`/`strlen` are already what `dbj_str*.h`
  uses underneath).

## The shape a future wire-in would take

Before `#include "uthash.h"`, in whatever file first reaches for it:

```c
#define HASH_NONFATAL_OOM 1
#define uthash_nonfatal_oom(obj) DBJ_ERR_LOG("uthash: out of memory adding %p", (void *)(obj))
#define uthash_malloc(sz)         DBJ_MALLOC(sz)
#define uthash_free(ptr, sz)      DBJ_FREE(ptr)

#include <dbj_log.h>
#include "uthash.h"
```

All four overrides must come before the `#include` — uthash's own
`#ifndef` guards only take the caller's definition if it already exists
at that point.

## Not yet decided

- Whether "logged and silently skipped" (the macro-only fix above) is
  good enough, or whether call sites need the `HASH_COUNT`/`HASH_FIND`
  check to actually detect a failed add.
- Whether `uthash_expand_fyi`/`uthash_noexpand_fyi` are worth wiring to
  `DBJ_LOG` too, or left alone.
- Nothing here has been smoke tested yet — that's the next step, not
  this one.
