---
version: 0.1
---

# Fonts solution: test results

## bbc.com live run (2026-12-28)

Launched the real binary (`bin/speculator_dbg`), drove it to `https://bbc.com`, and
visually inspected the result at several scroll depths, to verify the
`@font-face` parse/fetch work (`fonts_solution.md` steps 2-3) and the rest of
the renderer hold up against a real, font-heavy page — not just that the code
compiles.

Launch and interaction used a small custom X11/XTest helper
(`xsend.c`, built against the already-installed `libx11-dev`/`libxtst-dev`)
to send `Ctrl+E`, type the URL, and scroll, since no `xdotool` was available.
Screenshots were cropped to the speculator window's own geometry only.

**What happened:**

- The first tab came up already pointed at `bbc.com`.
- The page rendered cleanly through several screens of scrolling: headline +
  hero image, the 4-item "More on Cuba Strike" thumbnail row, a multi-column
  headline grid, a 2-up "Only From the BBC" feature block with full-bleed
  images, and a horizontally-scrolling "Recommended Audio" row — all laid out
  correctly, text wrapping properly, no overlapping or garbled content.
- One blank gray rectangle appeared between two sections (a video/embed
  placeholder bbc.com normally fills with a JS player) — expected, since JS
  execution is out of scope per CLAUDE.md, not a rendering bug.
- `speculator.log` showed no warnings or errors for the whole session:
  fontconfig resolved the three generic keywords at startup as usual, one tab
  loaded, and on a clean `SIGTERM` the shutdown line reported **21.7% of the
  15 MB TLSF heap** at peak — comfortably under budget.

No code changes were made or needed as part of this run.
