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
status: tbd
uid: 2026-12-28-font-face-support
---

# @font-face support

- [@font-face support](#font-face-support)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Font formats this can actually load](#font-formats-this-can-actually-load)
  - [Roadmap](#roadmap)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

**Caveat Emptor**

This is an AADR, it is meant to be decided and adopted, not shelved. If it is not `done` yet, so it has not been decided. Folder `architecture/feasible/` holds AADRs while they are weighed against requirements and against other directions before application changes. Do not implement straight from this doc while its status is `tbd`; wait for it to `done` first.

## Decision and reason

Proposed: a page's own `@font-face` rule is parsed into a family name and a `src` list, the
referenced font file is fetched the same way an `<img>`'s `src` already is, and the decoded
font is registered under its declared family name so `font-family` can match it instead of
always falling back to a bundled font. Gated by a new `speculator.ini` key,
`render_fonts`, off by default, same shape and same reasoning as the existing
`render_images`:

```ini
# off by default: font-family only ever matches the two bundled fonts (Poppins, Ubuntu)
# on: a page's own @font-face rules are parsed, the first loadable src is fetched and
# decoded, and font-family can match it by name -- anything not loadable falls back to
# today's bundled-name match exactly as before
render_fonts = true
```

The reason this is proposed rather than assumed worth doing: it is real network and CPU
cost per distinct family on a page (same shape as image loading), for a benefit that is
purely visual fidelity, never functional -- the page renders and reads fine today with the
bundled substitute. Off by default keeps that cost opt-in, same reasoning as
`render_images`.

## Context

`include/CSS/parser.h`'s `FontFamily` enum has exactly two members, `FONT_POPPINS` and
`FONT_UBUNTU` -- "the bundled fonts page text can use". `src/CSS/declarations.c`'s
`readFontFamily()` walks a `font-family` list looking for a literal match against those two
names only; anything else, including a real `@font-face`-declared family, falls through to
`FONT_POPPINS`. There is no `@font-face` parsing anywhere in the codebase today, and no
network fetch of a font file.

This was raised while comparing Speculator's rendering of bbc.com against Firefox's: part of
the visual gap (line wraps, heading sizes, card heights all drifting from Firefox's layout
over a long page) traces back to every page silently getting Poppins metrics instead of its
own declared typeface, compounding across a long page.

## Architecture

Not yet drawn. When this moves to `doing`, add a drawio diagram here (same convention as
[../allocator_choice.md](../allocator_choice.md)'s) showing: a page's style sheet parsed for `@font-face`
rules into a family-to-src table; a loader fetching and decoding the first loadable `src`
per family, the same way `pictures.c` fetches and decodes images; `font-family` lookup
checking that table before the bundled Poppins/Ubuntu match.

Three pieces, each an extension of a mechanism this codebase already has:

- **Parsing**: `CSS/parser.c` gains an `@font-face` case alongside its existing `@media`
  handling (see [../../logic/the_pipeline/the_pipeline.md](../../logic/the_pipeline/the_pipeline.md), [../css_media/css_media.md](../css_media/css_media.md)), producing a small per-page table of
  `{family name, src list}` instead of a DOM/layout node.
- **Fetching and decoding**: a loader shaped like `browser/pictures.c`'s `PictureLoad` --
  one thread, `fetchUrlSyncBinary()` per family (the same call `fetchPicture()` already
  makes), `TTF_OpenFontRW()` on the bytes that come back instead of `IMG_Load_RW()` --
  cancelled and collected the same way a tab's in-flight pictures are today.
- **Lookup**: `readFontFamily()`'s closed two-entry match becomes "check this page's loaded
  table first, then the bundled two names, then `FONT_POPPINS`" -- the bundled fallback
  path stays exactly as it is now.

## Font formats this can actually load

SDL_ttf wraps FreeType2, which reads TrueType and OpenType (`.ttf`/`.otf`) directly. A real
`@font-face` rule's `src` list on the modern web lists `.woff2` (Brotli-compressed) first,
sometimes `.woff` after it, with a `.ttf`/`.otf` fallback last or absent entirely. FreeType
has no WOFF2 support at all, and only decodes plain WOFF on newer builds. A first
implementation that only tries the first `src` entry will miss almost every real page's
font; it has to walk the list for a `format()` hint it can actually load, which may be the
last entry or may not exist. Deciding whether to add a WOFF2 decoding step (so the common
case works) or accept the bundled fallback for any page offering only WOFF2 is an open
question this AADR does not resolve -- note it before implementation starts, do not guess at
it mid-change.

## Roadmap

1. Parse `@font-face` (family name, `src` list with `format()` hints) into a per-page table;
   no fetch yet.
2. Fetch the first entry in a `src` list that is a format FreeType can read today
   (`.ttf`/`.otf`, and plain `.woff` if the linked FreeType build supports it); decode via
   `TTF_OpenFontRW()`; register under the declared family name.
3. Extend `readFontFamily()`'s lookup to consult that table before the bundled names.
4. Decide the WOFF2 question above, once it is clear how much real-page fidelity is lost
   without it.
5. Multiple weights/styles per family (`font-weight`/`font-style` in the same `@font-face`
   rule, or several rules sharing a family name) stay out of scope until a single weight
   works end to end.

## Consequences

- A page with several distinct custom families costs one fetch and one decode per family,
  the same shape `render_images` already costs per distinct picture, including the same
  per-tab cancellation path `pictures.c` already has for in-flight loads.
- Each loaded `TTF_Font` and the font-file bytes behind it live in the same TLSF pool as
  everything else on the page -- see [../allocator_choice.md](../allocator_choice.md) -- so a page with many
  heavy font files competes with DOM/layout/pictures for the same small heap.
- Until the WOFF2 question (above) is settled and acted on, any page whose loadable `src`
  entries are all WOFF2 still falls back to today's bundled Poppins/Ubuntu match --
  `render_fonts = true` buys nothing on such a page yet.
- No existing `src/` call site changes until this is implemented: today's bundled-only
  behavior, described in Context, stays exactly as it is while this AADR's status is `tbd`.
- [system_font_matching.md](system_font_matching.md) changes the same lookup site (a plain
  `font-family: Arial, sans-serif` with no `@font-face` in sight) -- the two cannot be
  decided independently; see that AADR's "Relation to @font-face support".

---

(c) 2026 by dbj@dbj.org | MIT license
