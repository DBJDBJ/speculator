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
uid: 2026-12-28-system-font-matching
---

# System font matching

- [System font matching](#system-font-matching)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Relation to @font-face support](#relation-to-font-face-support)
  - [Roadmap](#roadmap)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

Proposed: add `fontconfig` as a build dependency, and resolve a `font-family` value against
the machine's actually-installed fonts through it -- both the CSS generic keywords
(`sans-serif`, `serif`, `monospace`, ...) and a specific named font (`Arial`, `Helvetica`,
`Segoe UI`, ...) -- instead of today's closed two-member match. `FcFontMatch()` returns a
file path for whatever the system considers the best match (on a typical Linux box:
DejaVu Sans, Liberation Sans/Serif/Mono, Noto, the Ubuntu font, depending what is
installed); that path is opened with `TTF_OpenFont()` exactly as the two bundled fonts are
today. The two bundled fonts (Poppins, Ubuntu) stay as the last-resort fallback for a
machine with no fontconfig, or no match at all -- and stay bundled regardless of this AADR,
for two reasons unrelated to that fallback role: Speculator's own chrome (address bar, tab
bar, status bar, settings, context menu) renders with `poppins_regular`/`poppins_bold`
directly, a code path this AADR never touches; and a fontconfig match depends on what is
installed on the machine running Speculator, so a deterministic test fixture -- one whose
rendered output does not depend on the test machine's installed fonts -- needs a font that
is never subject to that matching, which only a bundled one can guarantee.

Unlike [font_face_support.md](font_face_support.md), this is local disk lookup only, no network fetch, so the
cost per page is much smaller -- an open question below is whether that changes the
off-by-default convention the rest of `speculator.ini` uses.

## Context

A plain `font-family: Arial, sans-serif` -- with no `@font-face` in sight -- is far more
common on real pages than an actual custom web font. Today it hits the exact same closed
match as everything else does: `include/CSS/parser.h`'s two-member `FontFamily` enum,
matched by `src/CSS/declarations.c`'s `readFontFamily()`, defaulting to bundled Poppins for
any name it does not recognize, generic keywords included. No fontconfig call, nor any
other system-font discovery, exists anywhere in the codebase; `ldd bin/speculator` pulls in
`libfreetype.so.6` (through `SDL_ttf`) and nothing font-related beyond it.

This is the same conversation that produced [font_face_support.md](font_face_support.md): a real browser mostly
does not bundle body-text fonts either -- it asks the OS, through fontconfig on Linux --
and that gap, not only the `@font-face` one, is part of why Speculator's rendering of a
real page drifts from Firefox's.

## Architecture

Not yet drawn. When this moves to `doing`, add a drawio diagram here (same convention as
[../allocator_choice.md](../allocator_choice.md)'s) showing: a `font-family` value going through fontconfig
(`FcConfigSubstitute`/`FcDefaultSubstitute`/`FcFontMatch`) to a file path, that path opened
through `TTF_OpenFont()` and cached, with the two bundled fonts as the path taken when
fontconfig is unavailable or returns no match.

- **Dependency**: `libfontconfig-dev` at build time, `libfontconfig1` (almost always already
  present on a Linux desktop) at run time -- added to the Quick-start `apt install` line in
  `CLAUDE.md`/`README.md`.
- **Matching**: one `FcFontMatch()` call per distinct `font-family` value seen on a page,
  not per element -- cached for the page's lifetime the same way a `TTF_Font*` is already
  kept open and reused rather than reopened per element.
- **Fallback**: `FcFontMatch()` failing, fontconfig failing to initialize, or the resolved
  file failing to open through `TTF_OpenFont()`, all fall through to today's exact bundled
  match -- this path must never be allowed to crash or leave text unrendered.

## Relation to @font-face support

This and [font_face_support.md](font_face_support.md) both change the same lookup site
(`readFontFamily()`/`FontFamily`), so they cannot be decided independently of each other --
whichever lands second has to account for the other's table, not re-close the enum a second
time. Proposed precedence, most specific first: a page's own `@font-face`-registered font
(author's explicit intent) -- then a fontconfig match for a named or generic CSS font -- then
the bundled Poppins/Ubuntu hard fallback, which never fails, as the guaranteed floor under
both.

Open question this AADR does not resolve: whether fontconfig matching defaults to on, given
its cost is CPU/disk only, no network, unlike `@font-face`'s fetch -- or whether it stays
behind an opt-in `speculator.ini` key for consistency with `render_images`/the proposed
`render_fonts`. Decide this once both AADRs are ready to move past `tbd` together, not for
one in isolation.

## Roadmap

1. **Done.** Link `fontconfig`, confirm `FcInit()` succeeds, confirm `FcFontMatch()` returns a
   usable file path for the CSS generic keywords first (`sans-serif`, `serif`, `monospace`) --
   smallest possible slice, no enum change yet. `libfontconfig-dev`/`-lfontconfig` added to the
   Makefile and the Quick-start `apt install` line; `src/CSS/system_fonts.c` (new,
   `include/CSS/system_fonts.h`) calls `FcInit()`/`FcFontMatch()` for the three generic
   keywords and logs each resolved file path (or a warning) once at startup, from `main()`.
   `FontFamily`/`readFontFamily()` untouched, as planned for this step.
2. Extend `readFontFamily()`'s result type past the closed enum to carry either a bundled
   enum value or a resolved file path, and open the latter through `TTF_OpenFont()`, cached
   per distinct family per page.
3. Match named fonts (`Arial`, `Helvetica`, `Segoe UI`, ...), not only the generic keywords.
4. Settle the default-on-or-off question above, together with
   [font_face_support.md](font_face_support.md)'s precedence and defaults, before either moves past `tbd`.

## Consequences

- The same page can render in a visibly different font depending on what is actually
  installed on the machine running Speculator -- this is real browsers' own behavior, not a
  bug, but it does mean a screenshot-based comparison against Firefox is only valid for
  machines sharing a similar installed-font set -- and is exactly why the bundled fonts in
  `assets/` are not going away: they are the deterministic fixture this project's own tests
  and comparisons render against instead.
- One more external library the project depends on and the Quick-start install line must
  list; `libfontconfig1` is close to universal on a Linux desktop already, but this is still
  a dependency surface that did not exist before.
- Each resolved `TTF_Font*` lives in the same TLSF pool as everything else a page loads --
  see [../allocator_choice.md](../allocator_choice.md) -- same accounting concern as
  [font_face_support.md](font_face_support.md)'s Consequences already note for its own loaded fonts.
- No existing `src/` call site has changed yet: today's bundled-only behavior, described in
  Context, stays exactly as it is until this AADR's Roadmap is actually carried out.

---

(c) 2026 by dbj@dbj.org | MIT license
