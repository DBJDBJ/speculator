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
status: done
uid: 2026-12-28-malformed-html
---

HTTP result codes, what do we do about them? ![alt text](image-2.png)

# Malformed HTML

- [Malformed HTML](#malformed-html)
  - [Decision and reason](#decision-and-reason)
  - [Context](#context)
  - [Per-error handling](#per-error-handling)
  - [Architecture](#architecture)
  - [Consequences](#consequences)

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

These are not bugs in Speculator's own code. Every row in the table below is a syntax or
structure error in the HTML *content* fetched from a given URL -- a real page, out in the
wild, not well formed. `src/HTML/dom_parse.c`'s own top-of-file comment already says so
plainly: "Every non-void element must be closed ... errors, not repaired as in a browser
... For HTML from the wild use a full HTML5 parser, for example lexbor." This AADR is about
whether that stays the final word, or whether a handful of the most common real-world slips
are worth recovering from anyway, the way a real browser silently does.

Caught live, not invented: a plain `make run` session against two real sites hit two of the
rows below and failed to load at all.

![cnn.com: "Failed to load cnn.com, line 1758: duplicate attribute"](image.png)
![clarivate.com: "Failed to load clarivate.com, line 723: closing tag does not match"](image-1.png)

## Decision and reason

Proposed: recover from the error inside the existing parser -- Stage 2 of
[the_pipeline.md](../../../logic/the_pipeline/the_pipeline.md), `dom_parse.c` -- not by
replacing it with a full HTML5 tokenizer (lexbor), and not by leaving every one of these as a
hard failure either. The table below treats each of the parser's 18 distinct
syntax/structure failures on its own, because they are not equally recoverable: most have one
unambiguous, spec-matching fix (a duplicate attribute's later copy is simply discarded, per
the real HTML5 spec); one (`closing tag does not match`) only has an *approximate* fix, since
the real spec's answer (the "adoption agency algorithm") is exactly the kind of generalized
machinery [the repo's core principles](../../../../CLAUDE.md#core-coding-principles) ask this
codebase to avoid; and two are not recoverable at all, because there is nothing to render
(`no root element`) or nothing was even parsed (`out of memory`, a resource failure, not a
markup error, and not a row in this table).

The reason a full HTML5 parser (lexbor) is not the proposed answer: the two real failures
caught above are both from the ordinary, boring end of malformed HTML -- a duplicated
attribute, a mis-nested closing tag -- not exotic cases that need a spec-complete state
machine to handle. A handful of targeted recovery rules, each matching what a real browser
actually does for that one case, covers the evidence in hand without pulling in a second HTML
engine. If real-world coverage turns out to need more than this, lexbor stays the documented
escape hatch, exactly as the file's own comment already says.

## Context

Enumerated directly from the code, not from memory: every `fail(...)` call site in
`src/HTML/dom_parse.c` is one distinct error the parser can report; `fail()` itself is "the
first error wins" (`p->error` is set once, every parse either fully succeeds or stops at the
first error found). Three sites all report `"out of memory"` (a `DBJ_MALLOC` failure) -- a
resource failure, not a markup error, and excluded from the table below for that reason.
Two of the table's rows share one message, `"'>' expected"`, raised from two different call
sites for the same reason (a tag's `>` never arrives) -- listed once.

Both screenshots above were produced by running the actual debug build (`bin/speculator_dbg`)
against the real site, not staged -- `line 1758`/`line 723` are `dom_parse.c`'s own line
counter at the point `fail()` was called, folded into `err.message` the same way for every
row here.

## Per-error handling

Each row gets its own `HtmlParseError` tag (see [Architecture](#architecture)) instead of
staying a bare string, so the table below *is* the exhaustive `switch` body, not prose beside
the code that could drift from it.

| Tag (`HtmlParseError`) | `fail()` message | Where (`dom_parse.c`) | Real-browser-equivalent fix | Proposed |
|---|---|---|---|---|
| `HTML_ERR_DUPLICATE_ATTRIBUTE` | `duplicate attribute` | line 388 | first occurrence wins, later ones are dropped | **Recover**: ignore the later attribute instead of failing |
| `HTML_ERR_CLOSE_WITHOUT_OPEN` | `closing tag without opening tag` | line 452 | a stray end tag with nothing open is ignored | **Recover**: ignore the tag, keep parsing |
| `HTML_ERR_CLOSE_MISMATCH` | `closing tag does not match` | line 454 | the "adoption agency algorithm" (out of scope here) | **Recover, approximately**: search the open-element stack for a matching ancestor; if found, implicitly close everything above it; if not found, ignore the stray tag |
| `HTML_ERR_ATTR_VALUE_EXPECTED` | `attribute value expected` | line 400 | `attr=` with nothing after it becomes `attr=""` | **Recover**: treat as an empty value |
| `HTML_ERR_ATTR_VALUE_UNCLOSED` | `attribute value not closed` | line 395 | an unterminated quote runs to the tag's end | **Recover**: take everything up to `>` (or EOF) as the value |
| `HTML_ERR_ATTR_NAME_EXPECTED` | `attribute name expected` | line 386 | a stray character where a name was expected is skipped | **Recover**: skip one character, keep scanning attributes |
| `HTML_ERR_TAG_UNCLOSED` | `tag not closed` | line 380 | EOF inside a tag implicitly closes it | **Recover**: only at EOF, with whatever attributes were parsed so far |
| `HTML_ERR_RAWTEXT_UNCLOSED` | `script, style, title or textarea not closed` | line 427 | EOF inside raw-text content implicitly closes it | **Recover**: only at EOF |
| `HTML_ERR_COMMENT_UNCLOSED` | `comment not closed` | line 442 | an unterminated `<!--` runs to EOF as one comment | **Recover**: close it at EOF |
| `HTML_ERR_PI_UNCLOSED` | `'<?' not closed` | line 445 | an unterminated bogus comment runs to EOF | **Recover**: close it at EOF |
| `HTML_ERR_BANG_UNCLOSED` | `'<!' not closed` | line 448 | an unterminated bogus comment runs to EOF | **Recover**: close it at EOF |
| `HTML_ERR_UNKNOWN_BANG` | `only <!DOCTYPE> expected` | line 449 | an unrecognised `<!...>` is treated as a bogus comment, not an error | **Recover**: ignore any `<!...>` that is not `<!DOCTYPE>`, instead of requiring it |
| `HTML_ERR_GT_EXPECTED` | `'>' expected` | lines 456, 476 | a malformed tag is closed at the next `>` found | **Recover**: skip ahead to the next `>`, keep whatever was parsed so far |
| `HTML_ERR_SECOND_ROOT` | `second root element` | line 465 | extra top-level content is folded into the one document | **Recover**: ignore anything after the first root element closes |
| `HTML_ERR_TEXT_OUTSIDE_ROOT` | `text outside the root element` | line 371 | stray top-level text is folded into the document | **Recover**: ignore it, keep parsing |
| `HTML_ERR_ELEMENT_UNCLOSED` | `element not closed` | line 496 | every still-open element is implicitly closed at EOF | **Recover**: close them all at EOF |
| `HTML_ERR_NAME_EXPECTED` | `name expected` | line 109 | a bare `<` with no valid tag name becomes literal text | **Recover**: treat the `<` as text, resume scanning after it |
| `HTML_ERR_NO_ROOT` | `no root element` | line 497 | nothing -- a document with no element at all | **Not recoverable**: there is no DOM to build; keep today's error page |

17 of the 18 rows have a real-browser-equivalent recovery this codebase can approximate
without new machinery; one (`no root element`) genuinely has nothing to recover into.

## Architecture

The real forgiving parsers (the WHATWG HTML5 spec itself, foremost) are not forgiving by way
of scattered cleverness -- every one of their parse errors is a *named* condition with one
*defined* recovery action, listed once, in full. That is the shape to copy, not a pile of
local patches: `fail()`'s current `const char *why` string became a proper tagged value,
`HtmlParseError` (one tag per row above, plus `HTML_ERR_NONE` and
`HTML_ERR_OUT_OF_MEMORY`), with an exhaustive `switch`/no-`default` `errorMessage(HtmlParseError)`
turning any tag back into the string the error page shows for the two still-unrecoverable
rows:

```c
/* No default case: -Wswitch-enum forces a decision here the day a 20th
   HtmlParseError tag is ever added, instead of it silently falling through. */
static const char *errorMessage(HtmlParseError error)
{
    const char *message = "";
    switch (error)
    {
    case HTML_ERR_DUPLICATE_ATTRIBUTE: message = "duplicate attribute"; break;
    case HTML_ERR_CLOSE_MISMATCH:      message = "closing tag does not match"; break;
    /* ...one case per row above... */
    case HTML_ERR_NO_ROOT:             message = "no root element"; break;
    }
    return message;
}
```

As implemented, there is no single `recoverFrom()` dispatcher: a uniform `(parser *, bool)`
signature could not actually fit every row's differing local context (some need to splice
text, some walk the open-element chain, some just move the cursor). Instead each recovery
site calls a small shared `recover(const parser *p, HtmlParseError error)` that only logs
(`DBJ_WARN_LOG("recovered from malformed HTML, line %zu: %s", ...)`, via a shared `lineAt()`
helper) and deliberately leaves `p->error` unset, and the call site itself -- still living
beside the scanning code that already detects that case, e.g. inside `dom_attrs()` for
`HTML_ERR_DUPLICATE_ATTRIBUTE`, inline in `dom_parse()`'s `</` branch for
`HTML_ERR_CLOSE_MISMATCH` -- immediately follows with whatever that row's own continuation
is (`continue`, a cursor skip via the shared `skip_to_tag_end()` helper, or falling through
into the existing close-tag code). Every recovery still logs, so a recovered page is visibly
different from a clean one in `speculator.log`, never a silent, forced fix; only
`HTML_ERR_OUT_OF_MEMORY` and `HTML_ERR_NO_ROOT` still call the unchanged `fail()`.

Not yet drawn. A drawio diagram here (same convention as
[../allocator_choice.md](../allocator_choice.md)'s) would show: a `fail()`-turned-`recover()`
call site raising a tagged `HtmlParseError`; `errorMessage()`'s exhaustive `switch` mapping a
tag back to text; and the two still-hard-failing tags reaching `errorPage()`, same as today.

No new subsystem and no second parser: every recovery lives in `src/HTML/dom_parse.c`, beside
the function that already owns that concern -- not a rewrite, and not a call out to lexbor.

## Consequences

- A page that previously hard-failed on any of the 17 recoverable rows now renders something,
  the same trade a real browser already makes -- the result is a best-effort reconstruction of
  what the page's broken markup probably meant, not a guarantee that it is read back exactly
  as written.
- `no root element` (and the excluded `out of memory` resource failure) still produce today's
  exact error page -- there is genuinely nothing to render in either case.
- `fail()`'s "first error wins, stop the parse" meaning no longer applies to every call site --
  a call site whose `HtmlParseError` tag recovers must not set `p->error` at all, so
  `DBJ_RESULT_IS_ERR` stays reserved for a parse that truly produced no usable DOM, not for
  every syntax slip a real page happens to contain. The exhaustive `switch` in `recoverFrom()`
  is what keeps this decision in one place instead of one judgment call per call site.
- The `closing tag does not match` fix is an approximation of the real HTML5 "adoption agency
  algorithm", picked deliberately instead of implementing that algorithm -- it will not match
  a real browser's output on every deeply mis-nested page, only on the common case the
  clarivate.com evidence above actually shows.
- No existing call site changes until this is implemented: today's exact hard-fail behavior,
  described in Context, stays exactly as it is until this AADR's rows actually run.

**Live-verified (2026-12-29):** both screenshots above were re-run against the implemented
`dom_parse.c` in `bin/speculator_dbg`. cnn.com now parses past all its `duplicate attribute`
rows and clarivate.com past its `closing tag does not match` run, and both render a real page
instead of "Failed to load"; `speculator.log` shows the expected `recovered from malformed
HTML, line N: ...` line for each.

- **Known limitation, separate from this AADR:** cnn.com's full HTML is large (~26,600
  lines); recovering instead of bailing early means the parser now builds a much bigger
  DOM/layout tree for it than before. At the default 15 MB TLSF heap
  (`speculator_memory = 15` in `bin/speculator.ini`) this hit a pre-existing, unrelated fatal
  abort, `Out of memory: appendLayoutNode` (`src/HTML/layout_tree.c:16`), on this one heavy
  page -- a capacity limit of the existing fixed-size allocator (see
  [../allocator_choice.md](../allocator_choice.md)), not a defect in the recovery logic
  itself. Raising `speculator_memory` (96 MB was enough in testing) avoids it; left as a
  configuration/capacity decision outside this AADR's scope rather than changed here.

---

(c) 2026 by dbj@dbj.org | MIT license
