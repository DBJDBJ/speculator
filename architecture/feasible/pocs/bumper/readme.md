---
ver: 0.1
description: "This is standalone POC. It uses nothing and nothiung is using it from the repo."
status: none
---

GCC command line: 
`gcc -std=c23 -Wall -Wextra -pedantic-errors main.c bump_t.c tab_array_t.c -o tabs`

## Heap or stack

Both stack or heap builds, now share one signature:

```c
bump_make_result_t bump_make(void *memory, size_t size);
```

### Usage guide

| Build | `memory` | `size` | `bump_free` |
|---|---|---|---|
| `-DBUMP_HEAP_BASED` | must be `nullptr` | usable size | frees the block |
| not defined | your block, aligned to `max_align_t` | whole block, header included | only nulls your pointer |

`BUMP_HEAP_BASED` appears in code only in `bump_t.c`; the header just mentions it in a comment. Calling `bump_make` the wrong way for the build returns `BUMP_BAD_ARG`. Without the macro, `bump_t.c` contains no `malloc` or `free` at all.

**Your `main.c`** 

For the heap build:

```c
bump_make_result_t made = bump_make(nullptr, 64 * 1024);
```

For the caller's block aka "stack based":

```c
alignas(max_align_t) static unsigned char memory[64 * 1024];
bump_make_result_t made = bump_make(memory, sizeof memory);
```

The `tab_array_t` files are unchanged either way.

```
gcc -std=c23 -DBUMP_HEAP_BASED main.c bump_t.c tab_array_t.c -o tabs
gcc -std=c23 -fno-strict-aliasing main.c bump_t.c tab_array_t.c -o tabs
```

I tested both builds with the array on top: growth, exhaustion, wrong arguments and double free all pass, with sanitizers and at `-O2`. 

### Encapsulation

## What is hidden

bump_t and tab_array_t are opaque. Their structs, helpers and growth policy exist only in the .c files.
tab_array_get returns a copy of the tab, never a pointer into the array, so growth cannot leave you with a dangling pointer.

`bump_make` and `tab_array_make` return the handle inside their own result types.
`tab_array_t` itself lives in the bump, so it has no free function.
I added `tab_array_set` and `tab_array_count`, because you can no longer reach items or count directly.
bump_free takes bump_t ** and sets your pointer to nullptr, so a second call is harmless.

## What stays public

`tab_t`: it is passed by value, so the caller must see it. The `{ int id; }` in `tab_array_t.h` is a placeholder; replace it with yours.
Result types: callers have to read delimiter, `ok` and `err`.

After `bump_reset`, the array handle is dead too, so call `tab_array_make` again.

`main.c` and a separate test (growth, exhaustion, bad arguments, reset, double free) both pass, clean under strict flags and sanitizers. 

---
&copy; dbj&dbj.org & Claude Code | Lisense MIT