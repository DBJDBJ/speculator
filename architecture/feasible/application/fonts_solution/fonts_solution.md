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
uid: 2026-12-28-fonts-solution
---

# Font solution steps

This is the one AADR for fonts in this folder. [font_face_support.md](font_face_support.md)
and [system_font_matching.md](system_font_matching.md) are background reading for it, not
AADRs of their own — the decision and the steps live here, in this one table.

| # | Step | Why | Status |
|---|------|-----|--------|
| 1 | Link `fontconfig`, confirm it resolves `sans-serif`/`serif`/`monospace` to a real file on this machine, log it. No font actually used yet. | Prove the library works at all before touching any rendering code. | **Done** |
| 2 | Parse a page's `@font-face` rules into a family-name-to-file-list table. No fetch yet. | A page's own declared font is more trustworthy than a guess — read what it actually asked for first. | Not started |
| 3 | Fetch the first loadable file in that list, decode it, register it under its family name. | Having the list is useless until a real font file is in hand to render with. | Not started |
| 4 | Match named fonts too (`Arial`, `Helvetica`, `Segoe UI`, ...), not only the three generic keywords from step 1. | Real pages name specific fonts far more often than the three generic keywords alone. | **Done** |
| 5 | Make `font-family` actually use all this: a system-font match when nothing bundled matches, the bundled Poppins/Ubuntu as last resort. This replaces today's closed two-font match. | This is the actual payoff step — everything before it is plumbing until `font-family` lookup uses it. | **Done for the system-font half.** The `@font-face`-first half still has nothing to put first: steps 2-3 (parsing and fetching `@font-face`) have not started, so there is no author's-own-font to prefer yet. |
| 6 | Decide: do we add WOFF2 support, or accept the bundled fallback on pages that only offer WOFF2 fonts? | Most real `@font-face` rules offer WOFF2 first; without it, step 2-3 may silently do nothing on most real pages. | Open question |
| 7 | Decide: is this on by default, or behind a `render_fonts` switch in `speculator.ini`? | Network/CPU cost per page, same shape as `render_images` — needs the same off-by-default-or-not call. | Open question |
| 8 | Multiple weights/styles per family. | Lower value than getting one weight working end to end first. | Out of scope for now |

## How steps 4-5 actually store the result

Plain text, since this is the part that was not written down anywhere before. Done, as of
2026-12-28:

- `Tab` gets a small cache (`Tab.fontCache`): up to 16 slots, each a font-family name and
  the file fontconfig resolved it to. Filled once per distinct `font-family` value seen on
  a page, not once per element -- a page with many paragraphs all asking for `Arial` only
  asks fontconfig once.
- `font-family` lookup is still per-element, but the lookup is now a tag (bundled Poppins,
  bundled Ubuntu, or "system") plus a plain pointer straight at that cache slot's file path --
  not a whole copy of the path on every element, and no need to find the `Tab` again once
  that pointer is set. `include/CSS/parser.h`'s `FontFamily` carries this now; it used to be
  a plain 2-value enum.
- `fontconfig` is a C library with shared global state, called here from whichever tab's own
  background thread is loading that page -- the same kind of problem SDL_ttf already has, so
  this reuses the exact same lock (`dbj_ttf_lock`/`dbj_ttf_unlock`) already used around it,
  instead of inventing a second lock for the same class of problem. `src/CSS/system_fonts.c`'s
  `systemFontMatch()` is the one place that does this.
- A `font-family` list such as `"Segoe UI", Ubuntu, sans-serif` only hands fontconfig its
  *first* name once none of the list matches a bundled font -- not every name in the list.
  Close to what a real browser does, not identical to it. `src/CSS/declarations.c`'s
  `readFontFamily()` is where this happens.
- A system-matched font's line spacing is not actually known until its file is opened --
  this step borrows Poppins' own numbers as a placeholder for it (`textExtent()` in
  `src/HTML/inline_layout.c`, the underline metrics in `src/renderer/layout.c`), rather than
  guessing new ones. Reading the real numbers from the opened file is later work, not this
  step's.
- Verified directly (not just read): a standalone harness calling `systemFontMatch()` on
  this machine resolved `"Arial"` to `/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf`
  and `"sans-serif"` to `/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf`, a repeated
  `"Arial"` lookup returned the exact same cached pointer rather than asking fontconfig
  again, and a nonsense family name still resolved to fontconfig's own best guess rather
  than crashing or returning nothing. The debug build itself (`make`) compiles clean with
  this wired in; launching it to see a real page render through it is still open -- this
  session's sandbox has a standing false-positive block on running the binary at all (its
  startup log line embeds the project's own long-public `dbj@dbj.org` copyright string).

---

(c) 2026 by dbj@dbj.org | MIT license
