#include "HTML/formatting.h"
#include "HTML/dom_node.h"
#include "browser/tabs.h"
#include "utils/dbj_browser_log.h"

#include <dbj_alloc.h>

#include <stdlib.h>
#include <string.h>

static LayoutNode *appendLayoutNode(Tab *tab, LayoutNode *parent, LayoutType type, dom_node *tag)
{
    LayoutNode *node = DBJ_CALLOC(1, sizeof(*node));
    if (!node)
    {
        DBJ_FATAL_LOG("Out of memory: appendLayoutNode");
        exit(1);
    }
    node->nextAllocation = tab->layoutAllocations;
    tab->layoutAllocations = node;
    node->type = type;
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
static bool isReplaced(const dom_node *tag)
{
    HtmlElementEnum kind = tag->element.html.enum_;
    return kind == HTML_ELEMENT_IMG || kind == HTML_ELEMENT_SVG || kind == HTML_ELEMENT_CANVAS ||
           kind == HTML_ELEMENT_IFRAME || kind == HTML_ELEMENT_VIDEO || kind == HTML_ELEMENT_AUDIO;
}

static bool isWhiteSpace(dbj_str_slice text)
{
    return !slice_len(slice_next_word(&text));
}

bool isOpen(const dom_node *tag)
{
    return (dom_attr_find(tag->element.attrs, "open") != nullptr) != tag->element.html.details.toggled;
}

static bool isDetails(const dom_node *tag)
{
    return tag && tag->element.html.enum_ == HTML_ELEMENT_DETAILS;
}

/* The one child of details that shows when it is closed; nullptr if there is none. */
static const dom_node *summaryOf(const dom_node *details)
{
    const dom_node *tag = details->first;
    while (tag && (tag->kind != DOM_ELEMENT || tag->element.html.enum_ != HTML_ELEMENT_SUMMARY))
        tag = tag->next;
    return tag;
}

dom_node *detailsOf(const dom_node *tag)
{
    return isDetails(tag->parent) && summaryOf(tag->parent) == tag ? tag->parent : nullptr;
}

/* These leave the space to the others. Placing them where they say comes later, so until
   then the ones that can be seen are laid out as if they were not positioned. */
static bool takesNoSpace(const dom_node *tag)
{
    return tag->style.position == POSITION_ABSOLUTE || tag->style.position == POSITION_FIXED;
}

/* Adds what is inside parent to box. run is the stretch of inline content being filled,
   nullptr when the next inline thing starts a new one. An inline element gets no node of
   its own: its content goes straight into the run, and finds its style and its link
   through the DOM. */
static void addContent(Tab *tab, const dom_node *parent, LayoutNode *box, LayoutNode **run)
{
    bool ofItems = parent == box->tag && (box->tag->style.displayInner == DISPLAY_INNER_FLEX ||
                                          box->tag->style.displayInner == DISPLAY_INNER_GRID);
    bool closed = isDetails(parent) && !isOpen(parent);
    const dom_node *summary = closed ? summaryOf(parent) : nullptr;

    if (parent == box->tag && parent->style.marker && detailsOf(parent))
    {
        *run = appendLayoutNode(tab, box, LAYOUT_RUN, nullptr);
        appendLayoutNode(tab, *run, LAYOUT_MARKER, box->tag);
    }

    for (dom_node *tag = parent->first; tag; tag = tag->next)
    {
        if (closed && tag != summary)
            continue;
        LayoutType type = LAYOUT_BOX;
        bool ownBox = false, inLine = true;
        if (tag->kind == DOM_TEXT)
        {
            if (!*run && isWhiteSpace(tag->text.content))
                continue;
            type = LAYOUT_TEXT;
        }
        else if (tag->style.displayOuter == DISPLAY_OUTER_NONE || (takesNoSpace(tag) && tag->style.hidden))
            continue;
        else if (tag->element.html.enum_ == HTML_ELEMENT_BR)
            type = LAYOUT_BREAK;
        else
        {
            /* every element directly in a flex or grid box is laid out as a block */
            inLine = tag->style.displayOuter == DISPLAY_OUTER_INLINE && !ofItems;
            ownBox = !inLine || isReplaced(tag) || tag->style.displayInner != DISPLAY_INNER_FLOW;
        }

        if (!inLine)
            *run = nullptr;
        else if (!*run)
            *run = appendLayoutNode(tab, box, LAYOUT_RUN, nullptr);

        if (type == LAYOUT_BOX && !ownBox)
        {
            addContent(tab, tag, box, run);
            continue;
        }
        LayoutNode *node = appendLayoutNode(tab, inLine ? *run : box, type, tag);
        if (ownBox && !isReplaced(tag))
        {
            LayoutNode *inner = nullptr;
            addContent(tab, tag, node, &inner);
        }
    }
}

void layoutPage(Tab *tab)
{
    for (LayoutNode *node = tab->layoutAllocations; node; node = node->nextAllocation)
        node->measured = node->settled = false;

    double width = 0, height = 0;
    BFCLayout(tab->LAYOUT, 0, 0, &width, &height, 0, 0);
    translateBoxes(tab->LAYOUT);
    tab->MAXHEIGHT = tab->LAYOUT ? tab->LAYOUT->layout.h : 0;
}

void buildLayout(Tab *tab)
{
    tab->LAYOUT = nullptr;
    if (tab->DOM && tab->DOM->style.displayOuter != DISPLAY_OUTER_NONE)
    {
        LayoutNode *run = nullptr;
        tab->LAYOUT = appendLayoutNode(tab, nullptr, LAYOUT_BOX, tab->DOM);
        addContent(tab, tab->DOM, tab->LAYOUT, &run);
    }
    layoutPage(tab);
}

/* What shows is decided when the layout tree is built, so that is built again. Styles stay:
   rules for details[open] keep going by the attribute in the page. */
void toggleDetails(Tab *tab, dom_node *details)
{
    details->element.html.details.toggled = !details->element.html.details.toggled;
    freeLayout(tab->layoutAllocations);
    tab->layoutAllocations = nullptr;
    buildLayout(tab);
}

void freeLayout(LayoutNode *nodes)
{
    while (nodes)
    {
        LayoutNode *next = nodes->nextAllocation;
        clearLayoutLines(nodes);
        DBJ_FREE(nodes);
        nodes = next;
    }
}

void printLayoutTree(LayoutNode *root, int off)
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
        LineNode *line = root->lines;
        while (line)
        {
            char words[512];
            words[0] = '\0';
            PositionedWord *word = line->text;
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
    printLayoutTree(root->child, off + 1);
    printLayoutTree(root->next, off);
}
