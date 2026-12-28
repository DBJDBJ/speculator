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
| 4 | Match named fonts too (`Arial`, `Helvetica`, `Segoe UI`, ...), not only the three generic keywords from step 1. | Real pages name specific fonts far more often than the three generic keywords alone. | Not started |
| 5 | Make `font-family` actually use all this: a page's own `@font-face` font first, then a system-font match, then the bundled Poppins/Ubuntu as last resort. This replaces today's closed two-font match. | This is the actual payoff step — everything before it is plumbing until `font-family` lookup uses it. | Not started |
| 6 | Decide: do we add WOFF2 support, or accept the bundled fallback on pages that only offer WOFF2 fonts? | Most real `@font-face` rules offer WOFF2 first; without it, step 2-3 may silently do nothing on most real pages. | Open question |
| 7 | Decide: is this on by default, or behind a `render_fonts` switch in `speculator.ini`? | Network/CPU cost per page, same shape as `render_images` — needs the same off-by-default-or-not call. | Open question |
| 8 | Multiple weights/styles per family. | Lower value than getting one weight working end to end first. | Out of scope for now |

---

(c) 2026 by dbj@dbj.org | MIT license
