---
version: 0.3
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
uid: 2026-12-28-fonts-solution
---

# Font solution steps

This is the one AADR for fonts in this folder. [font_face_support.md](font_face_support.md)
and [system_font_matching.md](system_font_matching.md) are background reading for it, not
AADRs of their own — the decision and the steps live here, in this one table. Both are now
`status: none`, since this AADR is done and they served their purpose as background reading
for it.

| # | Step | Why | Status |
|---|------|-----|--------|
| 1 | Link `fontconfig`, confirm it resolves `sans-serif`/`serif`/`monospace` to a real file on this machine, log it. No font actually used yet. | Prove the library works at all before touching any rendering code. | **Done** |
| 2 | Parse a page's `@font-face` rules into a family-name-to-file-list table. No fetch yet. | A page's own declared font is more trustworthy than a guess — read what it actually asked for first. | **Done** |
| 3 | Fetch the first loadable file in that list, decode it, register it under its family name. | Having the list is useless until a real font file is in hand to render with. | **Done** |
| 4 | Match named fonts too (`Arial`, `Helvetica`, `Segoe UI`, ...), not only the three generic keywords from step 1. | Real pages name specific fonts far more often than the three generic keywords alone. | **Done** |
| 5 | Make `font-family` actually use all this: a system-font match when nothing bundled matches, the bundled Poppins/Ubuntu as last resort. This replaces today's closed two-font match. | This is the actual payoff step — everything before it is plumbing until `font-family` lookup uses it. | **Done**, including the `@font-face`-first half: `readFontFamily()` checks a page's own fetched `@font-face` fonts before a system match, see below. |
| 6 | Decide: do we add WOFF2 support, or accept the bundled fallback on pages that only offer WOFF2 fonts? | Most real `@font-face` rules offer WOFF2 first; without it, step 2-3 may silently do nothing on most real pages. | **Decided: yes, and it needs no extra code.** Verified directly: this machine's FreeType (2.14.2) links Brotli and opens a real `.woff2` file, from a file and from memory, through plain `TTF_OpenFont`/`TTF_OpenFontDPIRW` -- no decoder of our own. A FreeType build without Brotli would not have this, so step 3 still tries first and falls back gracefully rather than assuming it always works. The bbc.com live run exercised exactly that fallback path end to end with no crash or stall. |
| 7 | Decide: is this on by default, or behind a `render_fonts` switch in `speculator.ini`? | Network/CPU cost per page, same shape as `render_images` — needs the same off-by-default-or-not call. | **Decided: off by default**, same shape as `render_images`. A new `render_fonts` key in `speculator.ini` (see step 2-3 below). Confirmed live: `render_fonts` was left off (the default) during the bbc.com run, no font fetch was attempted, and the page still rendered correctly through the fallback path only, same as `render_images = false` would do for pictures. |
| 8 | Multiple weights/styles per family. | Lower value than getting one weight working end to end first. | **Out of scope confirmed** |
| 9 | Drop the bundled Poppins file. `FONT_POPPINS` becomes `FONT_DEFAULT`: the last-resort fallback (a page names no font, or names one nothing else matches) now resolves `"Noto Sans"` through fontconfig, same as any system-matched font-family, falling back further to the generic `"sans-serif"` alias. [ui_text_concept.md](../../concepts/ui_text_concept.md)'s CADR is superseded to match: Speculator's own chrome text (`chrome_font_regular`/`chrome_font_bold` in `renderer/renderer.c`, née `poppins_regular`/`poppins_bold`) resolves the same way instead of opening a bundled file, one path shared by both uses (`system_default_font_path()` in `css/system_fonts.c`). `assets/Poppins` (3.0 MB) removed. | **Done.** No rationale for Poppins specifically was ever on record (checked: present from the repo's very first commit, no design doc, no commit message). Verified on this machine: `fc-match "Noto Sans"`/`"Noto Sans:bold"` both resolve to a real `NotoSans-*.ttf`; a debug-build run rendered both chrome text (tab strip, address bar, status bar) and politika.rs's Cyrillic page content cleanly through the new path, no tofu, no crash, `speculator.log` free of errors. |
| 10 | Drop the bundled Ubuntu file and `FONT_UBUNTU` too, and with it the whole `reference_page_target.md` AADR that justified bundling it. `css_font_family_tag` shrinks to three tags: `FONT_DEFAULT`, `FONT_SYSTEM`, `FONT_FACE` — no bundled-font concept left at all. A page naming `font-family: Ubuntu` is now resolved exactly like any other named font: `@font-face` first, then a system match through fontconfig, then `FONT_DEFAULT`. | Bundling Ubuntu was only ever to make one specific page (`method.dbj.org`) match one specific Firefox screenshot pixel-for-pixel, word widths included — a determinism workaround for not having real font resolution yet. Firefox itself needs no font bundled to render that page; it just resolves `font-family` the normal way. Now that Speculator has the same resolution pipeline (`@font-face` + system match, steps 1-5 above), the workaround, and the AADR built to justify it, are both obsolete — and matching one downloaded page's exact pixels was never the right unit to scope a browser engine's correctness by in the first place. | **Done.** `assets/Ubuntu` (1.1 MB) removed; `architecture/feasible/application/reference_page_target/` deleted entirely (its other 12 steps' content is still in git history, not lost); the five docs that linked to it (`the_pipeline.md`, `css_selectors.md`, `css_values.md`, `css_media.md`, `supported_markup.md`) had those dead links removed. Clean rebuild, zero warnings; debug-build smoke test ran clean, no crash. |

> Diagramming tool to be used: drawio

![Stylesheet text parses into Tab.fontFaces. A page's own thread fetches the first loadable url() in it and writes the bytes back; once that happens the whole page is restyled. Looking a font-family up checks Tab.fontFaces first, falling through to a fontconfig match (cached in Tab.fontCache) and then to the bundled Poppins/Ubuntu, giving each element a FontFamily tagged union that render time opens a TTF_Font from, a file for the bundled and system fonts or memory for a fetched one.](fonts_solution.drawio.png)

Diagram source: [fonts_solution.drawio](fonts_solution.drawio) -- stale as of steps 9-10 above:
it still shows the last-resort fallback as "bundled Poppins/Ubuntu"; there is no bundled font
left at all now, only a fontconfig-resolved default. Not redrawn yet.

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
  this wired in. The sandbox block on launching the binary noted here turned out to be
  intermittent, not standing: `bin/speculator_dbg` launched clean and rendered `bbc.com`
  -- a page that leans on system-font matching throughout -- correctly through several
  screens of scrolling, with `speculator.log` free of errors. Full results in
  [font_solution_test_results.md](font_solution_test_results.md).

## How steps 2-3 work

Done, as of 2026-12-28. Plain text, written before coding it, same as steps 4-5's section
above:

- A new `render_fonts` key in `speculator.ini`, off by default -- same shape as
  `render_images`. Off: `@font-face` is parsed (it is cheap, no network) but never fetched,
  so nothing changes from today. On: the first loadable `src` entry is fetched.
- Parsing lives in `CSS/parser.c`, right where `@media` is already recognised: an
  `@font-face` block's `font-family` and `src` values are pulled out into a small per-page
  list (`Tab.fontFaces`, one entry per `@font-face` rule) -- not applied to any DOM tag,
  since `@font-face` does not style an element, it just declares a font.
- Fetching mirrors `browser/pictures.c` almost exactly: a thread per page, started once the
  page is otherwise ready (same moment `startPictures()` already starts), takes the first
  `url(...)` entry in `src`'s own comma list (skipping only a `local(...)` entry, which
  names an already-installed font, not something to fetch) and fetches it with the same
  `fetchUrlSyncBinary()` call `pictures.c` already uses -- no filtering by `format()` hint
  or file extension, since step 6 confirmed this machine's FreeType reads WOFF2 directly.
  The bytes are kept, not decoded into one fixed-size `TTF_Font` up front: like the bundled
  and system fonts, a fresh `TTF_Font` is opened per element at that element's own size,
  just from memory (`TTF_OpenFontDPIRW`) instead of from a file path -- and if that open
  ever fails (a format this FreeType build genuinely cannot read), the family falls through
  to a system match or the bundled fonts exactly as if nothing had been fetched.
- `readFontFamily()` checks this page's `fontFaces` for a family match *before* asking
  fontconfig -- an author's own declared font outranks a system-font guess, as already
  decided in [system_font_matching.md](system_font_matching.md)'s "Relation to @font-face
  support".
- Once a fetch finishes, the page is styled and laid out again from scratch (the same
  restyle `fitPage()` already does when a resize flips an `@media` condition) -- a fetched
  font can change which family every matching element actually uses, not just one box's
  size, so a narrower fix (like the one `render_images` uses for a single arrived picture)
  is not enough here.
- `FontFamily` (`include/CSS/parser.h`) gained a fourth tag, `FONT_FACE`, alongside the
  existing `FONT_SYSTEM` one -- a tagged union now, not a lone pointer field, since the two
  tags need two different pointer types (a path for `FONT_SYSTEM`, the `css_font_face`
  itself for `FONT_FACE`). Opening one for rendering (`openPageFont()` in
  `src/HTML/inline_layout.c`) wraps its fetched bytes in an `SDL_RWops`
  (`SDL_RWFromConstMem`) and opens that with `TTF_OpenFontDPIRW`, the same call the WOFF2
  verification under step 6 used from memory.
- Verified directly, the same way steps 4-5 were: a standalone harness linking the real
  `CSS/parser.c`/`selectors.c`/`media.c`/`font_face.c` confirmed a quoted `@font-face
  { font-family: "Lato"; src: ...; }` block parses into one `css_font_face` with its
  quotes stripped (`family` is compared, unquoted, against plain `font-family` values
  later, so a quoted declaration has to match an unquoted use), its full `src` list intact,
  and `bytes` still null until something actually fetches it; a family-only rule with no
  `src` is correctly left out. A second harness exercised `firstLoadableUrl()` (the
  `src`-list scanner in `browser/font_faces.c`) against nine cases -- a bare `url()`, a
  `local()` before a `url()`, a `url()` followed by its own `format()`, a `src` with only
  `local()` entries (nothing fetchable), single and double quotes, a comma inside a quoted
  URL, an empty list, stray whitespace, and two `local()` entries before the real `url()`
  -- all nine passed. A third confirmed the `@font-face`-first precedence rule itself
  (`matchFontFace()` in `declarations.c`): a fetched face matches its family
  case-insensitively, the same family not yet fetched correctly falls through instead of
  matching, and a longer or different name does not match at all. The debug build (`make`)
  compiles clean, including with `-Wswitch-enum -Werror` on the files whose `switch` is
  over `FontFamilyTag`. The sandbox block on launching the real binary noted above for
  steps 4-5 turned out to be intermittent: `bin/speculator_dbg` launched clean this time
  and rendered `bbc.com` -- a real, font-heavy page -- correctly through several screens
  of scrolling, with `speculator.log` free of errors and a clean shutdown. Full results in
  [font_solution_test_results.md](font_solution_test_results.md).

---

(c) 2026 by dbj@dbj.org | MIT license
