---
version: 0.2
---

# The key requirement: 
**Is the middle tree necessary? No. Browsers skip it: their parser creates DOM nodes directly from the tokens, keeping a stack of open elements. They have to, because scripts can change the DOM while the page is still being parsed.
**
# dom_node: current state and future state

- **Current state:** `TagNode` holds everything any stage ever needed.
- **Future state:** `dom_node` holds the document and its computed style. Everything else moves to the stage that uses it.

![Each group of TagNode fields and where it goes. What it is, hierarchy, attributes, style and image fields go to dom_node. Painted words and the box go to LayoutNode. Matched CSS rules become temporary in the apply styles step. isClosing stays in ItemNode only. type, attr_class and attr_style are dropped.](dom_node_future.drawio.png)

Diagram source: [dom_node_future.drawio](dom_node_future.drawio)

## Current state

[parser.h](../../../../include/HTML/parser.h#L19), 712 bytes per node, comments shortened and fields grouped:

```c
typedef struct TagNode{
    /* what it is */
    int isText;
    int isClosing;
    char* name;
    char* content;
    char* contentStorage;
    int type;
    HtmlElement element;

    /* hierarchy */
    struct TagNode* next;
    struct TagNode* prev;
    struct TagNode* child;
    struct TagNode* parent;
    struct TagNode* lastChild;

    /* attributes */
    HashMap* attributes;
    ContentNode* classes;
    char* attr_href;
    char* attr_id;
    char* attr_class;
    char* attr_style;

    /* style */
    Styles style;
    ContentNode* styleContentNodes;

    /* layout and paint */
    Layout layout;
    Text* text;
    int imagePixelWidth;
    int imagePixelHeight;
    SDL_Surface* imageSurface;
    SDL_Texture* imageTexture;
} TagNode;
```

What is wrong with it:

- **Dead fields:** `type`, `attr_class`, `attr_style` and `lastChild` are never used. `src/` compiles without each of them.
- **A bug:** `layout` is read but never written. `tagLengthPx()` in [layout.c](../../../../src/HTML/layout.c#L18) wants the parent's size from it, always finds 0, and falls back to the window size. So a percentage width is a share of the window, not of the parent.
- **Slow append:** `appendChild()` walks all siblings to find the last one, while `lastChild` sits unused.
- **Duplicates:** the four `image*` fields repeat the `img` and `svg` arms `HtmlElement` already has. `attr_href`, `attr_id` and `classes` repeat what is in `attributes`.
- **No kind:** every text node carries the element fields, and every element the text fields.

## Future state, recommended

568 bytes per node, of which `Styles` is 464:

```c
typedef enum : unsigned char { DOM_ELEMENT, DOM_TEXT } dom_kind;

typedef struct dom_attr dom_attr;
struct dom_attr {
    dbj_str_slice name, value;
    char         *owned;              /* decoded value, or nullptr */
    dom_attr     *next;
};

typedef struct dom_node dom_node;
struct dom_node {
    dom_kind  kind;
    dom_node *parent, *first, *last, *prev, *next;
    Styles    style;                  /* text nodes inherit one too */
    union {
        struct {                      /* DOM_ELEMENT */
            HtmlElement   html;       /* which tag, plus image data for img and svg */
            dbj_str_slice name;
            dom_attr     *attrs;
        } element;
        struct {                      /* DOM_TEXT */
            dbj_str_slice content;
            char         *owned;      /* decoded text, or nullptr */
        } text;
    };
};
```

- **Tagged union:** `switch` on `kind`, no `default`, so `-Wswitch-enum` catches a kind nobody handles.
- **Same shape as [`html_node`](html_nodes.c):** building one from the other copies the slices and hands over the `owned` blocks. What `dom_node` adds is `prev`, `style` and `html`.
- **One place for attributes:** `id`, `class`, `href` and `style` are looked up in `attrs`.
- **`last` is used:** appending a child becomes one step.
- **Percentages:** the parent's size comes from its `LayoutNode`, which fixes the bug above.

One condition: slices point into the page source, so the `Tab` must keep the source as long as its DOM. Today the source is freed as soon as the DOM is built.

## Order of work

Each step builds and runs on its own:

1. Remove `type`, `attr_class` and `attr_style`. Use `lastChild` in `appendChild()`.
2. Fix percentages: take the parent's size from `LayoutNode`, then remove `layout`.
3. Move the `image*` fields into `HtmlElement`, `text` into `LayoutNode`, and `styleContentNodes` into the apply styles step.
4. Rename `TagNode` to `dom_node`, add `kind` and the union.
5. Keep the source in `Tab`, switch to slices and one `attrs` list, and build from `html_node`. `isClosing` goes here.

---

&copy; 2026 by Claude & dbj@dbj.org | MIT License
