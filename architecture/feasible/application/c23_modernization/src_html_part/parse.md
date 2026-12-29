---
version: 0.1
author: dbj@dbj.org
description: C23 pass detail — src/html's parse group (dom_parse.c, html_element.c)
statuses:
  - tbd
  - doing
  - done
  - none
status: done
uid: 2026-12-29-c23-src-html-parse
---

# parse — dom_parse.c, html_element.c

Part of [src_html_part.md](src_html_part.md). Pipeline stage 2: page
bytes in, the DOM tree out — `dom_parse.c` is the tokenizer/parser
itself, `html_element.c` is the tag-name-to-enum lookup table it (and
everything downstream) calls into.

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | step | status | comment |
|---|---|---|---|
| 1 | enum underlying type | <b class="dbj_done"></b> | `HtmlParseError`/`html_parse_error` got `: unsigned char`; standalone `-Wswitch-enum` compile of `dom_parse.c` stayed clean |
| 2 | `bool` flags | <b class="dbj_none"></b> | nothing found — both files already use `bool`/`int`-as-count correctly |
| 3 | snake_case rename | <b class="dbj_done"></b> | the table below, done; a stray cross-file comment reference in `dom_parse.c` itself (`open_page_font()`, naming `inline_layout.c`'s own function ahead of that group's turn) was caught and fixed in the same pass |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | `error_message`, `line_at` — both pure lookups, every call site already consumes the result; `make` rebuilds with zero warnings |

## Rename list

`dom_parse.c`:

| old | new |
|---|---|
| `HtmlParseError` (type) | `html_parse_error` |
| `errorMessage` | `error_message` |
| `lineAt` | `line_at` |

`html_element.c`:

| old | new |
|---|---|
| `HtmlElementNameEnum` (type — a struct, despite the name; misnomer predates this pass, not fixed here) | `html_element_name_enum` |
| `htmlElementNames` (file-scope array) | `html_element_names` |

`HTML_ELEMENT_NAMES_SIZE` stays `SCREAMING_SNAKE`, out of scope same as
every other AADR in this series. `html_element_from_name`'s
`DBJ_RESULT_ERR(HtmlElement, ...)`/`DBJ_RESULT_OK(HtmlElement, ...)`
seam argument stays the bare PascalCase token `HtmlElement` — the
`DBJ_MAKERESULT_DECL` seam convention, untouched by this pass, same as
every other `Name_` seam in the series.

No naming collision in this group.

---

(c) 2026 by dbj@dbj.org | MIT license
