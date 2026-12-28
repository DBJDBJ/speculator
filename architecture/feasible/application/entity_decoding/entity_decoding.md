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
uid: 2026-12-26-entity-decoding
---

<h1> Supported HTML entities</h1>

This table, in this file, is the record of which HTML character references `decodeEntities()` (`src/HTML/parser.c`) decodes, and to what extent. Implemented in text nodes only, not attribute values. An unrecognized named reference, or a malformed one missing its terminating `;`, is left exactly as written rather than decoded.

Status column uses the shared markup and colours from [dbj_statuses.md](../../../dbj_statuses.md): `yes` → done, `no` → tbd, `partial` → doing.

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | entity | status | comment |
|---|---|---|---|
| 1 | `&amp;` | <b class="dbj_done"></b> | decodes to `&` |
| 2 | `&lt;` | <b class="dbj_done"></b> | decodes to `<` |
| 3 | `&gt;` | <b class="dbj_done"></b> | decodes to `>` |
| 4 | `&quot;` | <b class="dbj_done"></b> | decodes to `"` |
| 5 | `&apos;` | <b class="dbj_done"></b> | decodes to `'` |
| 6 | `&nbsp;` | <b class="dbj_done"></b> | decodes to U+00A0 (non-breaking space) |
| 7 | `&#NNN;` (decimal numeric reference) | <b class="dbj_done"></b> | decodes to the UTF-8 encoding of codepoint NNN |
| 8 | `&#xHH;` / `&#XHH;` (hex numeric reference) | <b class="dbj_done"></b> | decodes to the UTF-8 encoding of codepoint HH |
| 9 | any other named reference (e.g. `&copy;`, `&mdash;`, `&hellip;`) | <b class="dbj_tbd"></b> | left exactly as written -- added here, and implemented, as each one turns up on a real page |
| 10 | malformed reference (no terminating `;` within 32 characters, e.g. bare `&`, `&amp` with no `;`) | <b class="dbj_done"></b> | left exactly as written; intentionally never decoded |

---

(c) 2026 by dbj@dbj.org | MIT license
