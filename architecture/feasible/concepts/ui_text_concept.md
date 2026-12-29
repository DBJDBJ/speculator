---
version: 0.2
author: dbj@dbj.org
description: Conceptual Architecture Decision Record (CADR)
statuses:
# tbd == To Be Decided
  - tbd
  - doing
  - done
# "not started", or "skip it for now"
  - none
# This CADR
status: done
uid: 2026-12-28-ui-text-concept
---

Caveat Emptor: by done in here we mean: the concept is decided and presented. Various LADRs and AADRs are, and will be, how this concept gets built.

# UI text

- [UI text](#ui-text)
  - [What is described, and decided](#what-is-described-and-decided)
  - [Conceptual Architecture](#conceptual-architecture)

## What is described, and decided

Two different kinds of words show up on screen at the same time, and they are not the same
thing:

- **Page text** -- the words of the web page itself. The page's own CSS says what font that
  should look like.
- **UI text** -- Speculator's own words: the address bar, the tabs, the bottom status bar,
  the settings panel, the right-click menu. No web page owns these words. No CSS touches
  them.

This document is only about the second kind: **UI text**.

## Conceptual Architecture

**The term "Conceptual Architecture" is defined in [DBJ Taxonomy](https://method.dbj.org/taxonomy/taxonomy_explained.html).**

UI text needs letters drawn on screen, and there is more than one way to do that:

1. **Raster font** -- a picture of each letter, drawn as-is. Fast, but blurry or blocky at
   any size that picture was not made for.
2. **System font** -- ask the computer itself which font it has, and use that. Looks native,
   but a different machine may show different letters.
3. **TTF font** -- one exact font file, shipped with Speculator, read and drawn the same way
   everywhere.

**Decided (2026-12-28): TTF font, for UI text.** Speculator ships its own Poppins font
files in `assets/`, opens them once on startup, and every piece of UI text is drawn from
those -- never a raster picture, never whatever font happens to be on the machine. This
never changes, no matter what a web page's own CSS asks for, and no matter what
[fonts_solution.md](../application/fonts_solution/fonts_solution.md) decides for *page*
text.

**Superseded (2026-12-29): system font, for UI text too.** The "never changes" guarantee
above traded option 2's downside away on purpose: a bundled file never looks different
machine to machine. That trade is reversed now -- UI text opens whatever file fontconfig
resolves `"Noto Sans"` to on this machine, falling back to the generic `"sans-serif"`
alias fontconfig always has an answer for (see `system_default_font_path()` in
`css/system_fonts.c`), the exact same mechanism [fonts_solution.md](../application/fonts_solution/fonts_solution.md)
already uses for *page* text's own last-resort fallback -- one answer for "what font with
nothing else to go on", not two. The reasoning: Poppins itself carried no documented
reason for being the one bundled choice (see that AADR's step for this), bundling a file
plus the Ubuntu one already bundled was two fonts' worth of disk for a guarantee nobody
had asked to keep, and a modern humanist sans close to Noto Sans is what virtually every
OS ships one of already -- the remaining machine-to-machine variation is the same
variation page text already accepts for a system-matched font-family.

---

(c) 2026 by dbj@dbj.org | MIT license
