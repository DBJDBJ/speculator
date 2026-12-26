
**Is the middle tree necessary? No. Browsers skip it: their parser creates DOM nodes directly from the tokens, keeping a stack of open elements. They have to, because scripts can change the DOM while the page is still being parsed.
**

### purpose of this poc is to show simple and effective html parser

On top of which speculator html renderer can be built

**`html_node` is a record of what was written. `dom_node` is a live object in a document.** The first is data, the second is a model with behaviour.

```
HTML text --parse--> html_node tree --build--> DOM tree <--> scripts, CSS, events
                     (what is written)         (what it means now)
```

| | `html_node` | `dom_node` |
|---|---|---|
| Represents | the source text | the current state of the document |
| Lifetime | fixed after the parse | changes all the time |
| Origin | only from the parser | parser or code (`createElement`) |
| Content | only what is in the file | also what the rules imply: a `<tbody>` you never wrote |
| Kinds | element, text | also document, comment, doctype, fragment... |
| Identity | none needed, it is a value | essential: two equal `<p>` are different objects |
| Behaviour | none | insert, remove, query, events |
| Memory | TLSF heap, `html_free` releases the whole tree | TLSF heap, nodes come and go individually |

`<input value="a">` shows it best. After the user types `b`:

- **`html_node`:** `value` is `a`, because that is what the file says.
- **DOM:** the attribute is still `a`, but the `value` property is `b`. The DOM holds state that the text never had.

The DOM is also not specific to HTML. It is an interface that SVG documents use too, and HTML is one way to write such a tree down.

**In your terms:** `html_node` belongs to the *technology* of reading a file, and the DOM is the *product* interface that others program against. They should stay decoupled.

**In C:** our struct has the same tree shape as a DOM (parent, first, last, next). Turning it into one means adding mutation and a document that owns the nodes. The memory scheme can stay: every node is its own block on the TLSF heap, so a single removed node can be freed. If you only read, query or transform HTML, you don't need a DOM.

## In here html_node has hierarchy pointers?

Yes, four of them, set once during the parse:

```c
html_node *parent, *first, *last, *next;
```

```
          ul
        /    \
   first      last
      /        \
     li --next--> li --next--> nullptr
     
   (each li: parent --> ul)
```

| Pointer | Needed for |
|---|---|
| `first`, `next` | the hierarchy itself; these two are enough to describe the tree |
| `parent` | going back up: `html_next` walks without recursion or a stack, and the parser returns to the enclosing element at `</li>` |
| `last` | appending a child in one step while parsing; nothing uses it afterwards |

There is no `prev`, so you can't step to the previous sibling directly. You would walk from `parent->first`. The DOM has it as `previousSibling`.

Visiting only the direct children looks like this:

```c
for (const html_node *c = ul->first; c; c = c->next)
    if (c->kind == HTML_ELEMENT) { /* each li */ }
```

The `kind` check matters in HTML, because the whitespace between the `<li>` tags is a text node too.

So having hierarchy pointers is not what separates `html_node` from a DOM node. Both have them. In ours they stay fixed after the parse, while in a DOM they change as nodes are inserted and removed.

---

&copy; 2026 by Claude & dbj@dbj.org | MIT License