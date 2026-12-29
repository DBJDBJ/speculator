---
version: 0.1
author: dbj@dbj.org
description: Debug-build test results and the default-heap-size fix they led to
---

# Debug build test results, 2026-12-29

A post-refactor smoke test of `bin/speculator_dbg`, run right after the
`src/browser`/`src/renderer`/`src/network`/`include/network` C23 pass
([src_browser_part.md](src_browser_part.md),
[src_renderer_part.md](src_renderer_part.md),
[src_network_part.md](src_network_part.md),
[network_part.md](network_part.md)) landed, to confirm the renamed
code still behaves, not just still compiles.

## Tooling

This sandbox has no `xdotool`/`scrot`/ImageMagick, and `apt install`
needs an interactive password it can't supply. Two small throwaway
X11/XTest C programs were written instead (not part of the repo, not
committed): one finds the Speculator window by title and `XGetImage`s
it to a PNG, the other drives it via `XTestFakeKeyEvent`/
`XTestFakeMotionEvent`/`XTestFakeButtonEvent` (key chords, literal
text including punctuation, clicks, wheel-scroll). Same approach an
earlier session ([[speculator_sdl2_normalization]] in memory) used for
the same reason.

## What was tested

1. **The bundled test suite** -- `file://pages/chapter.html` and its
   five linked pages (`box_model`, `linked_stylesheet`, `selectors`,
   `text_wrapping`, `flex_layout`), clicked through one at a time with
   the browser's own back button between each. All five render
   correctly: nested margin/border/padding boxes, class/ID rules
   pulled from a linked stylesheet, tag/class/ID selector specificity,
   word-wrapping (including the deliberate unbreakable-long-word
   overflow case), and flex row/column layout with
   `align-items: center`. No crash, no warning.
2. **`edition.cnn.com`** -- loaded over the real network. The HTML
   parser recovered from several genuine real-world malformed-markup
   cases (mismatched closing tags, duplicate attributes), logging a
   `[WARN]` for each rather than failing. Page rendered: nav links,
   "Ad Feedback" text, image placeholder boxes.
3. **`www.bbc.com`** -- crashed the whole process on first attempt.
   See below.

## The bbc.com crash

```
[FATAL][src/html/inline_layout.c:337] Out of memory: add_item
```

`bin/speculator.ini` shipped with `speculator_memory = 15` (a 15 MB
TLSF pool); `src/main.c`'s own hardcoded fallback
(`heapDefaultMegabytes`, used only when the ini sets neither
`speculator_memory` nor `speculator_arena`) was smaller still, 5 MB.
`add_item` (`src/html/inline_layout.c`) allocates one `positioned_word`
per laid-out inline word while walking the DOM; bbc.com's homepage is
a large, deeply nested, image-and-link-heavy real page, and the pool
ran out mid-layout. `DBJ_FATAL_LOG` exits the whole process on an
allocation failure in this path by design (not a regression from the
C23 renaming pass -- this logic predates it), so one tab's layout
running out of memory took the entire browser down, every tab
included.

**Diagnostic**: temporarily set `speculator_memory = 120` in the ini
and retried. bbc.com loaded cleanly -- real fetched images, headlines,
nav -- and the status bar's own peak-usage readout settled at only
`4.5/120.0` MB once layout finished. That ruled out a leak: the
failure is a sharp *transient* spike while `add_item` is walking a
large DOM and allocating per-word structures before anything upstream
of it has freed, not a sustained high-water mark. The ini was reverted
to `15` afterward so the diagnostic change didn't linger uncommitted.

## Fix: default heap raised to 64 MB

Changed in this pass:

- `src/main.c`: `heapDefaultMegabytes` `5` → `64` -- the code's own
  fallback, used if `speculator_memory`/`speculator_arena` are both
  absent from the ini entirely.
- `bin/speculator.ini`: `speculator_memory` `15` → `64`, and its two
  explanatory comments updated to match.

### Why 64 MB, not the 120 MB that was only a diagnostic probe

120 MB was picked to comfortably clear the crash while debugging, not
measured as a minimum. The actual worst-case *transient* peak during
`add_item`'s walk was never pinned down precisely -- cornering it
would mean instrumenting `dbj_alloc`'s peak tracking mid-layout rather
than only at steady state, which is out of scope for a smoke test.
64 MB is a deliberately round, generous-but-not-wasteful middle
ground:

- It is the smallest clean multiple of the old 15 MB ini value that
  gives real headroom (roughly 4x), while staying well clear of the
  120 MB figure that was only ever a quick "make the symptom go away"
  probe, not a tuned floor.
- Speculator runs one *shared* TLSF pool across every open tab, not
  one pool per tab ([[corelib_adoption_plan]] in memory -- pool-per-Tab
  was planned but never wired), so the default has to clear the
  worst single-page transient spike this engine is likely to meet in
  normal use (a real, complex, modern news homepage like bbc.com/
  cnn.com), not just a simple test page -- that is exactly the class
  of page that just failed at 15 MB.
- It stays a small fraction of `dbj_alloc_available_ram_bytes() / 2`,
  the configured ceiling (`dbj_config_megabytes_or_exit`), on any
  machine with a couple of GB free, so it does not meaningfully
  change Speculator's footprint as a lightweight teaching/reference
  browser, and a page that still exceeds it can always raise
  `speculator_memory` further in the ini, same escape hatch as before.
- `make` rebuilds clean; relaunching with no ini edit at all now logs
  `64 MB TLSF heap` and bbc.com loads successfully out of the box
  (status bar: `4.5/64.0` MB, no `[FATAL]` in `bin/speculator.log`).

## Verification

- `make`: zero warnings/errors throughout.
- `pkill -f speculator_dbg; timeout 3 bin/speculator_dbg`: exit 124
  (still running, no crash) before and after the heap change.
- bbc.com reloaded with the new built-in 64 MB default (no ini edit):
  loads cleanly, `bin/speculator.log` has zero `FATAL` lines.
- `bin/speculator.ini` and `src/main.c` are the only files changed by
  this fix; the `speculator_memory = 120` diagnostic edit was reverted
  before this document was written, so `git status` shows only the
  intended `15`→`64` edits.

---

(c) 2026 by dbj@dbj.org | MIT license
