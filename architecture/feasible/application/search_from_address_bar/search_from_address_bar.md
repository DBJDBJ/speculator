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
uid: 2026-12-28-search-from-address-bar
---

# Search from the address bar

- [Search from the address bar](#search-from-the-address-bar)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

## Decision and reason

Proposed: on Enter, the address bar's text is only ever treated as a URL when it actually
looks like one -- it already names a scheme (`https://`, `file://`, ...), or it is a single
word with a dot in it and no spaces (`bbc.com`, `localhost:8080`). Anything else (`weather`,
`how do I center a div`) is sent instead to a configurable search engine, through a new
`speculator.ini` key:

```ini
# %s is replaced with the typed text, percent-encoded
speculator_search = "https://duckduckgo.com/html/?q=%s"
```

same shape and precedent as the existing `speculator_home` key. The default engine matters here more
than in a normal browser: Speculator runs no JavaScript, so the only search results page worth
defaulting to is one that is itself plain, server-rendered HTML without it -- DuckDuckGo's
`/html/` endpoint is built for exactly that (it is the same endpoint text-mode browsers like
Lynx are pointed at), unlike a mainstream search homepage.

The reason this needs a decision at all, rather than being obviously correct: a wrong or
over-eager heuristic either sends real hostnames to a search engine instead of loading them,
or sends real search queries to `curl` as if they were a URL -- both are the wrong failure, so
the two cases above are picked to be the cheap, unambiguous ends of that spectrum, not a
guess in the middle.

## Context

Verified directly by reading the current code, not assumed: typing anything into the address
bar and pressing Enter runs straight into `navigateTab()` with no interpretation at all.

- `src/browser/events.c`'s `SDLK_RETURN` handler takes `searchBar.text` (or a selected
  suggestion) completely verbatim and hands it to `navigateTab()`.
- `navigateTab()` (`src/browser/tabs.c`) only stores that string as `tab->src` and marks the
  tab `TAB_UNINITIALIZED` -- no scheme detection, no query encoding, nothing.
- Loading reaches `fetchUrlSync()`/`fetchUrlSyncBinary()` (`src/network/network.c`), which
  special-case only Speculator's own `file://` convention; everything else goes straight into
  `fetchSite()`'s `curl_easy_setopt(curl, CURLOPT_URL, url)`.
- A bare word like `weather` is not a URL `curl` can resolve, so `curl_easy_perform()` returns
  a non-`CURLE_OK` result and the user lands on `errorPage()`'s "Could not connect" page.
  There is no search fallback today -- this was confirmed by reading `fetchSite()`, not by
  running it, since a real network call is not needed to see the logic has no such branch.

There is already one precedent for a configurable URL-shaped `speculator.ini` key:
`speculator_home` (`include/utils/dbj_config.h`), used the same way this AADR proposes to use
`speculator_search`.

## Architecture

This is a pre-stage, not a patch inside an event handler. The pipeline LADR
([the_pipeline.md](../../../logic/the_pipeline/the_pipeline.md)) defines Stage 1, Network
fetch, as "takes a URL, produces raw bytes" -- the address bar's job is to be the thing that
hands Stage 1 a URL in the first place, same as a link click or a bookmark already does.
So this is **Stage 0: resolve address bar input**, sitting entirely before Stage 1, with its
own one-line contract: typed text in, a URL out. It does not produce bytes itself -- Stage 1
still does that, unchanged, once a real URL exists.

Not yet drawn. When this moves to `doing`, add a drawio diagram here (same convention as
[../allocator_choice.md](../allocator_choice.md)'s) showing this as its own box ahead of
Stage 1 in the pipeline diagram, not a branch inside Stage 1's own box.

One new, small, pure function -- not a branch added to the event handler:

```c
/* text as typed; never nullptr. Returns a heap url to navigate to, or nullptr on
   allocation failure. Caller takes ownership, same convention as the rest of this
   codebase's URL-returning functions (resolveURL(), fetchUrlSync(), ...). */
char *resolveAddressBarInput(const char *text);
```

living in its own small module (e.g. `src/browser/address_resolve.c`), with the
looks-like-a-url check and the `search_url`-template substitution both inside it, so it is
testable on its own, the same way `firstLoadableUrl()` was unit-tested standalone for the
fonts work -- not two separate concerns mixed into `events.c`'s `SDLK_RETURN` branch. The
`SDLK_RETURN` handler changes by exactly one line: it calls this function to build `url`
instead of taking `searchBar.text` directly. Everything downstream of `navigateTab()` is
already correct and unaware of the difference, since a search results page loads exactly
like any other page.

## Consequences

- Anything that already looks like a URL navigates exactly as it does today -- no behavior
  change for the common case.
- A bare search term now costs one real network request to the configured search engine,
  same as any other navigation, with the same existing error-page fallback if that request
  itself fails (wrong default engine, offline, DNS failure).
- The default engine must stay one whose results render as real HTML with no JavaScript --
  swapping in a typical JS-heavy search homepage here would make this feature silently
  pointless (a page that loads but renders blank), not obviously broken.
- No existing call site changes until this is implemented: today's exact pass-through
  described in Context stays exactly as it is until this AADR's step runs.

---

(c) 2026 by dbj@dbj.org | MIT license
