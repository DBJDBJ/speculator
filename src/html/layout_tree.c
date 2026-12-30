#include "html/formatting.h"
#include "html/dom_node.h"
#include "browser/tabs.h"
#include "browser/page.h"
#include "utils/dbj_browser_log.h"

#include <dbj_alloc.h>

#include <stdlib.h>
#include <string.h>

/* identity decides which of parent/line actually vary; where only one value is ever
   possible for an identity, that identity's case does not ask for the other argument. */
[[nodiscard]] layout_behavior make_behavior(layout_type identity, layout_parent_relation parent, layout_text_line_relation line)
{
    switch (identity)
    {
    case LAYOUT_BOX:
        if (line == TEXT_LINE_CONTENT)
            return BEHAVIOR_BOX_TEXT_LINE_CONTENT;
        return parent == PARENT_FLEX_GRID_ITEM ? BEHAVIOR_BOX_FLEXGRID_NONE : BEHAVIOR_BOX_ORDINARY_NONE;
    case LAYOUT_RUN:
        return parent == PARENT_FLEX_GRID_ITEM ? BEHAVIOR_TEXTRUN_FLEXGRID_OWNS : BEHAVIOR_TEXTRUN_ORDINARY_OWNS;
    case LAYOUT_TEXT:
        return BEHAVIOR_PLAINTEXT_TEXT_LINE_CONTENT;
    case LAYOUT_BREAK:
        return BEHAVIOR_LINEBREAK_TEXT_LINE_CONTENT;
    case LAYOUT_MARKER:
        return BEHAVIOR_LISTMARKER_TEXT_LINE_CONTENT;
    }
    __builtin_unreachable(); /* no fake return; the switch has no default */
}

static layout_node *append_layout_node(page_t *page, layout_node *parent, layout_type type,
                                        layout_parent_relation parentRelation, layout_text_line_relation lineRelation,
                                        dom_node *tag)
{
    layout_node *node = DBJ_CALLOC(1, sizeof(*node));
    if (!node)
    {
        DBJ_FATAL_LOG("Out of memory: append_layout_node");
        exit(1);
    }
    node->nextAllocation = page->layoutAllocations;
    page->layoutAllocations = node;
    node->type = type;
    node->behavior = make_behavior(type, parentRelation, lineRelation);
    node->tag = tag;
    node->parent = parent;
    if (parent)
    {
        if (parent->lastChild)
            parent->lastChild->next = node;
        else
            parent->child = node;
        parent->lastChild = node;
    }
    return node;
}

/* Elements drawn from something other than their children. */
[[nodiscard]] static bool is_replaced(const dom_node *tag)
{
    html_element_enum kind = tag->element.html.enum_;
    return kind == HTML_ELEMENT_IMG || kind == HTML_ELEMENT_SVG || kind == HTML_ELEMENT_CANVAS ||
           kind == HTML_ELEMENT_IFRAME || kind == HTML_ELEMENT_VIDEO || kind == HTML_ELEMENT_AUDIO ||
           kind == HTML_ELEMENT_SELECT;
}

[[nodiscard]] static bool is_white_space(dbj_str_slice text)
{
    return !slice_len(slice_next_word(&text));
}

bool is_open(const dom_node *tag)
{
    return (dom_attr_find(tag->element.attrs, "open") != nullptr) != tag->element.html.details.toggled;
}

[[nodiscard]] static bool is_details(const dom_node *tag)
{
    return tag && tag->element.html.enum_ == HTML_ELEMENT_DETAILS;
}

/* The one child of details that shows when it is closed; nullptr if there is none. */
[[nodiscard]] static const dom_node *summary_of(const dom_node *details)
{
    const dom_node *tag = details->first;
    while (tag && (tag->kind != DOM_ELEMENT || tag->element.html.enum_ != HTML_ELEMENT_SUMMARY))
        tag = tag->next;
    return tag;
}

dom_node *details_of(const dom_node *tag)
{
    return is_details(tag->parent) && summary_of(tag->parent) == tag ? tag->parent : nullptr;
}

/* These leave the space to the others. Placing them where they say comes later, so until
   then the ones that can be seen are laid out as if they were not positioned. */
[[nodiscard]] static bool takes_no_space(const dom_node *tag)
{
    return tag->style.position == POSITION_ABSOLUTE || tag->style.position == POSITION_FIXED;
}

/* Adds what is inside parent to box. run is the stretch of inline content being filled,
   nullptr when the next inline thing starts a new one. An inline element gets no node of
   its own: its content goes straight into the run, and finds its style and its link
   through the DOM. */
static void add_content(page_t *page, const dom_node *parent, layout_node *box, layout_node **run)
{
    bool ofItems = parent == box->tag && (box->tag->style.displayInner == DISPLAY_INNER_FLEX ||
                                          box->tag->style.displayInner == DISPLAY_INNER_GRID);
    layout_parent_relation directChildRelation = ofItems ? PARENT_FLEX_GRID_ITEM : PARENT_ORDINARY;
    bool closed = is_details(parent) && !is_open(parent);
    const dom_node *summary = closed ? summary_of(parent) : nullptr;

    if (parent == box->tag && parent->style.marker && details_of(parent))
    {
        *run = append_layout_node(page, box, LAYOUT_RUN, directChildRelation, TEXT_LINE_OWNS, nullptr);
        append_layout_node(page, *run, LAYOUT_MARKER, PARENT_ORDINARY, TEXT_LINE_CONTENT, box->tag);
    }

    for (dom_node *tag = parent->first; tag; tag = tag->next)
    {
        if (closed && tag != summary)
            continue;
        layout_type type = LAYOUT_BOX;
        bool ownBox = false, inLine = true;
        if (tag->kind == DOM_TEXT)
        {
            if (!*run && is_white_space(tag->text.content))
                continue;
            type = LAYOUT_TEXT;
        }
        else if (tag->style.displayOuter == DISPLAY_OUTER_NONE || (takes_no_space(tag) && tag->style.hidden))
            continue;
        else if (tag->element.html.enum_ == HTML_ELEMENT_BR)
            type = LAYOUT_BREAK;
        else
        {
            /* every element directly in a flex or grid box is laid out as a block */
            inLine = tag->style.displayOuter == DISPLAY_OUTER_INLINE && !ofItems;
            ownBox = !inLine || is_replaced(tag) || tag->style.displayInner != DISPLAY_INNER_FLOW;
        }

        if (!inLine)
            *run = nullptr;
        else if (!*run)
            *run = append_layout_node(page, box, LAYOUT_RUN, directChildRelation, TEXT_LINE_OWNS, nullptr);

        if (type == LAYOUT_BOX && !ownBox)
        {
            add_content(page, tag, box, run);
            continue;
        }
        layout_parent_relation relation = inLine ? PARENT_ORDINARY : directChildRelation;
        layout_text_line_relation lineRelation = inLine ? TEXT_LINE_CONTENT : TEXT_LINE_NONE;
        layout_node *node = append_layout_node(page, inLine ? *run : box, type, relation, lineRelation, tag);
        if (ownBox && !is_replaced(tag))
        {
            layout_node *inner = nullptr;
            add_content(page, tag, node, &inner);
        }
    }
}

void layout_page(page_t *page)
{
    for (layout_node *node = page->layoutAllocations; node; node = node->nextAllocation)
        node->measured = node->settled = false;

    double width = 0, height = 0;
    bfc_layout(page->LAYOUT, 0, 0, &width, &height, false, false);
    translate_boxes(page->LAYOUT);
    page->MAXHEIGHT = page->LAYOUT ? page->LAYOUT->layout.h : 0;
}

void build_layout(page_t *page)
{
    page->LAYOUT = nullptr;
    if (page->DOM && page->DOM->style.displayOuter != DISPLAY_OUTER_NONE)
    {
        layout_node *run = nullptr;
        page->LAYOUT = append_layout_node(page, nullptr, LAYOUT_BOX, PARENT_ORDINARY, TEXT_LINE_NONE, page->DOM);
        add_content(page, page->DOM, page->LAYOUT, &run);
    }
    page->layout(page);
}

/* What shows is decided when the layout tree is built, so that is built again. Styles stay:
   rules for details[open] keep going by the attribute in the page. */
void toggle_details(page_t *page, dom_node *details)
{
    details->element.html.details.toggled = !details->element.html.details.toggled;
    free_layout(page->layoutAllocations);
    page->layoutAllocations = nullptr;
    page->build_layout(page);
}

void free_layout(layout_node *nodes)
{
    while (nodes)
    {
        layout_node *next = nodes->nextAllocation;
        clear_layout_lines(nodes);
        DBJ_FREE(nodes);
        nodes = next;
    }
}

void print_layout_tree(layout_node *root, int off)
{
    if (!root)
        return;

    constexpr int indentBufferSize = 64;
    char indent[indentBufferSize];
    int indentLen = off < indentBufferSize / 2 - 1 ? off : indentBufferSize / 2 - 1;
    memset(indent, ' ', indentLen * 2);
    indent[indentLen * 2] = '\0';

    if (root->type == LAYOUT_RUN)
    {
        DBJ_LOG("%s<Anonymous Tag %.1f %.1f %.1f %.1f>", indent, root->layout.x, root->layout.y, root->layout.w, root->layout.h);
        line_node *line = root->lines;
        while (line)
        {
            char words[512];
            words[0] = '\0';
            positioned_word *word = line->text;
            while (word)
            {
                strncat(words, " ", sizeof(words) - strlen(words) - 1);
                strncat(words, word->word ? word->word->content : "[]", sizeof(words) - strlen(words) - 1);
                word = word->next;
            }
            DBJ_LOG("%s", words);
            line = line->next;
        }
    }
    else if (root->type == LAYOUT_MARKER)
        DBJ_LOG("%s<Marker>", indent);
    else if (root->tag && root->tag->kind == DOM_ELEMENT)
        DBJ_LOG("%s%.*s <%.1f %.1f %.1f %.1f>", indent,
                (int)slice_len(root->tag->element.name), slice_ptr(root->tag->element.name),
                root->layout.x, root->layout.y, root->layout.w, root->layout.h);
    else if (root->tag && root->tag->kind == DOM_TEXT)
    {
        dbj_str_slice content = root->tag->text.content;
        int previewLen = (int)(slice_len(content) < 10 ? slice_len(content) : 10);
        DBJ_LOG("%s<Text: %.*s>", indent, previewLen, slice_ptr(content));
    }
    else
        DBJ_LOG("%s<nullptr>", indent);
    print_layout_tree(root->child, off + 1);
    print_layout_tree(root->next, off);
}
