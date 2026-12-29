---
version: 0.1
author: dbj@dbj.org
description: C23 pass detail — src/html's serialize group (serialize.c)
statuses:
  - tbd
  - doing
  - done
  - none
status: done
uid: 2026-12-29-c23-src-html-serialize
---

# serialize — serialize.c

Part of [src_html_part.md](src_html_part.md). Outside the six-stage
page pipeline entirely — this is the Ctrl+Shift+C "copy the parsed
HTML and its collected stylesheets" feature, walking the DOM back out
to an HTML string. The only file in this directory whose `int`
return values are genuinely boolean rather than already `bool`.

<style>
b.dbj_tbd, b.dbj_doing, b.dbj_done, b.dbj_none { display:inline-block; border:none; font-weight:bold; color:#000; padding:1px 6px; border-radius:3px; white-space:nowrap; }
b.dbj_tbd { background:#f4a6a6; } b.dbj_doing { background:#f7e27a; } b.dbj_done { background:#a8dca8; } b.dbj_none { background:#fff; }
b.dbj_tbd::before { content:"t.b.d."; } b.dbj_doing::before { content:"doing"; } b.dbj_done::before { content:"done"; } b.dbj_none::before { content:"none"; }
</style>

| uid | step | status | comment |
|---|---|---|---|
| 1 | enum underlying type | <b class="dbj_none"></b> | no file-local enum here — `SerializedHtmlPtr`'s error code lives in `include/html`, out of this pass's scope |
| 2 | `bool` flags | <b class="dbj_done"></b> | 10 functions and 4 locals, done — see below. This pass's only `bool` step in the whole directory |
| 3 | snake_case rename | <b class="dbj_done"></b> | the table below, done; no stray cross-file references found |
| 4 | `[[nodiscard]]` | <b class="dbj_done"></b> | all 10 renamed functions — each call site in `serialize_parsed_html` already consumes the result via `ok = ...`/`if (...)`, so none had to be walked back; `make` rebuilds with zero warnings |

## `bool` flags

Ten `static int`-returning functions are plain success/fail disguised
as `int`, the same pattern every other AADR in this series has
converted:

```
$ grep -noE '^static\s+int\s+[a-zA-Z_]+\(' serialize.c
19:static int appendHTML(
54:static int appendHTMLString(
62:static int appendSlice(
67:static int appendTagStart(
86:static int appendParsedStyles(
133:static int isStylesheetLink(
143:static int hasChildElement(
153:static int containsTagElement(
165:static int appendParsedNode(
168:static int appendParsedElement(
```

(`appendParsedNode` has a forward declaration and a definition, both
`int`; both become `bool`.)

Four locals in the function that drives all of them are genuine
booleans too, used with `&&`/`!`/`|=`:

```
$ sed -n '219,234p' serialize.c
    HtmlBuffer buffer = {0};
    int ok = 1;
    defer { if (!ok) DBJ_FREE(buffer.data); }

    int hasHtml = 0;
    int hasHead = 0;
    int hasBody = 0;

    hasHtml = containsTagElement(tab->DOM, HTML_ELEMENT_HTML);
    for (const dom_node *node = tab->DOM; node; node = node->next)
    {
        if (node->kind == DOM_ELEMENT)
        {
            hasHead |= node->element.html.enum_ == HTML_ELEMENT_HEAD;
            hasBody |= node->element.html.enum_ == HTML_ELEMENT_BODY;
        }
    }
```

`ok`, `hasHtml`, `hasHead`, `hasBody` → `bool`; their `1`/`0`
initializers → `true`/`false`. `|=` on `bool` works exactly as it does
on `int` here — both sides are already 0/1-valued.

No naming collision in this group — `HtmlBuffer`'s case-fold,
`html_buffer`, does not collide with its own parameter name `buffer`.

## Rename list

| old | new |
|---|---|
| `HtmlBuffer` (type) | `html_buffer` |
| `appendHTML` | `append_html` |
| `appendHTMLString` | `append_html_string` |
| `appendSlice` | `append_slice` |
| `appendTagStart` | `append_tag_start` |
| `appendParsedStyles` | `append_parsed_styles` |
| `isStylesheetLink` | `is_stylesheet_link` |
| `hasChildElement` | `has_child_element` |
| `containsTagElement` | `contains_tag_element` |
| `appendParsedNode` | `append_parsed_node` |
| `appendParsedElement` | `append_parsed_element` |

`DBJ_RESULT_ERR(SerializedHtmlPtr, ...)`'s seam argument stays the
bare PascalCase token `SerializedHtmlPtr` — the `DBJ_MAKERESULT_DECL`
seam convention, untouched by this pass, same as every other `Name_`
seam in the series.

---

(c) 2026 by dbj@dbj.org | MIT license
