---
version: 0.2
---

# HTML to DOM, proof of concept

The purpose of this POC is to show a simple and effective HTML parser, on top of which the Speculator HTML renderer can be built.

It is isolated: nothing here uses, or is used by, Speculator's own `src/`.

```
HTML text --dom_parse()--> dom_node tree <--> styles, layout, events
```

There is one tree. The parser creates DOM nodes directly from the text, as browsers do. They have to, because scripts can change the DOM while the page is still being parsed.

## Build and run

```sh
make          # debug build, leaves ./dom_parse here
make run      # parses sample.html and prints the tree
```

| File | What it is |
|---|---|
| `dom_node.h` | the node, its attributes, and placeholders for `Styles` and `HtmlElement` |
| `dom_parse.c` | the parser, the tree functions, and a demo `main()` |
| `sample.html` | the test page |
| `simple/` | the earlier version, which built a separate `html_node` tree |
| `dom_node_discussion/` | how `dom_node` was arrived at |

`lib/` and `tlsf/` are not used by this build.

## Use it from a program

```c
#define DOM_NO_MAIN
#include "dom_parse.c"

dom_result r = dom_parse(text, len);
if (r.error) { /* r.offset is where parsing stopped */ }
...
dom_free(r.root);          /* before you release text */
```

| Function | Does |
|---|---|
| `dom_parse` | text to tree; on error it frees what it built and `root` is `nullptr` |
| `dom_append` | adds a node as the last child of another |
| `dom_remove` | takes a node, with everything below it, out of its tree; frees nothing |
| `dom_next` | the next node in document order, without recursion |
| `dom_free` | frees a whole tree |

## The node

A `dom_node` is an element or a text. `kind` says which, and only that arm of the union is valid.

| `kind` | Has |
|---|---|
| `DOM_ELEMENT` | `html` (which tag), `name`, `attrs` |
| `DOM_TEXT` | `content`, `owned` |

Both kinds have `style`, which the parser leaves zeroed. Working out styles is a later step.

### Hierarchy

```
          ul
        /    \
   first      last
      /        \
     li <-prev/next-> li

   (each li: parent --> ul)
```

| Pointer | Needed for |
|---|---|
| `first`, `next` | the tree itself; these two are enough to describe it |
| `parent` | going back up, so `dom_next` needs no recursion and no stack |
| `last` | adding a child in one step |
| `prev` | the previous sibling, and taking a node out without a search |

The direct children only:

```c
for (const dom_node *child = ul->first; child; child = child->next)
    if (child->kind == DOM_ELEMENT) { /* each li */ }
```

The `kind` check matters, because the whitespace between the `<li>` tags is a text node too.

### Memory

- Names, values and text are slices: they point into the source text. The source must live as long as the DOM.
- Text containing entities, such as `&amp;`, is decoded into its own heap block, and `owned` points to it.
- Every node, attribute and decoded string is a separate block, so a DOM that changes can release a single node.

## What it accepts

Well formed HTML that you control:

- one root element, UTF-8
- every element closed, except the void ones such as `<br>` and `<img>`
- attributes quoted, unquoted, or without a value

`<li>a<li>b` and `<b><i>x</b></i>` are errors here, not repaired as in a browser. Comments and `<!DOCTYPE>` are skipped and make no nodes. About 30 named entities are known; others stay as written.

---

&copy; 2026 by Claude & dbj@dbj.org | MIT License
