#include "HTML/layout.h"
#include "HTML/parser.h"
#include "browser/tabs.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_tab_pool.h"

#include <string.h>

static LayoutNode *allocateLayoutNode(Tab *tab)
{
    LayoutNode *node = tabCalloc(&tab->pool, 1, sizeof(*node));
    if (node)
    {
        node->nextAllocation = tab->layoutAllocations;
        tab->layoutAllocations = node;
    }
    return node;
}

static LayoutNode *wrapInlineNode(Tab *tab, LayoutNode *node)
{
    LayoutNode *wrapper = allocateLayoutNode(tab);
    if (!wrapper)
        return nullptr;
    wrapper->child = node;
    wrapper->lastChild = node;
    wrapper->parent = node->parent;
    wrapper->prev = node->prev;
    wrapper->type = 2;
    node->parent = wrapper;
    node->prev = nullptr;
    return wrapper;
}

typedef struct
{
    LayoutNode *parent;
    LayoutNode *first;
    LayoutNode *last;
    int returnLayout;
} LayoutSiblings;

static LayoutNode *createLayoutTree(Tab *tab, TagNode *root, LayoutNode *parent,
                                   int *parentChanged);

static int startsInlineRun(const TagNode *tag)
{
    return !tag->prev && tag->parent && tag->parent->style.displayOuter == DISPLAY_OUTER_BLOCK;
}

static int isInlineParent(const LayoutNode *node)
{
    return node && (node->type == 2 ||
                    (node->tag && node->tag->style.displayOuter == DISPLAY_OUTER_INLINE));
}

static void moveToBlockParent(LayoutSiblings *siblings, LayoutNode *node)
{
    while (isInlineParent(siblings->parent))
        siblings->parent = siblings->parent->parent;

    node->parent = siblings->parent;
    siblings->last = siblings->parent ? siblings->parent->lastChild : nullptr;
}

static void attachSibling(LayoutSiblings *siblings, LayoutNode *node)
{
    if (!siblings->first)
        siblings->first = node;
    if (siblings->parent)
        siblings->parent->lastChild = node;
    siblings->last = node;
}

static int appendTextLayout(Tab *tab, LayoutSiblings *siblings, LayoutNode *node,
                            int *parentChanged)
{
    TagNode *tag = node->tag;
    if (startsInlineRun(tag) || (tag->prev && tag->prev->style.displayOuter == DISPLAY_OUTER_BLOCK))
    {
        LayoutNode *wrapper = wrapInlineNode(tab, node);
        if (!wrapper)
            return 0;
        if (siblings->parent && siblings->parent->lastChild)
            siblings->parent->lastChild->next = wrapper;
        attachSibling(siblings, wrapper);
        siblings->parent = wrapper;
        siblings->last = node;
        node->child = createLayoutTree(tab, tag->child, node, parentChanged);
    }
    else
    {
        if (siblings->parent && siblings->parent->lastChild)
            siblings->parent->lastChild->next = node;
        attachSibling(siblings, node);
    }
    return 1;
}

static void appendBlockLayout(Tab *tab, LayoutSiblings *siblings, LayoutNode *node,
                              int *parentChanged)
{
    TagNode *tag = node->tag;
    node->child = createLayoutTree(tab, tag->child, node, parentChanged);

    if (isInlineParent(siblings->parent) ||
        (tag->prev && (tag->prev->isText || tag->prev->style.displayOuter == DISPLAY_OUTER_INLINE)))
    {
        if (!tag->prev)
            siblings->returnLayout = 0;
        *parentChanged = 1;
        moveToBlockParent(siblings, node);
    }

    if (siblings->last)
        siblings->last->next = node;
    node->prev = siblings->last;
    attachSibling(siblings, node);
}

static int appendInlineLayout(Tab *tab, LayoutSiblings *siblings, LayoutNode *node,
                              int *parentChanged)
{
    TagNode *tag = node->tag;
    int needsWrapper = *parentChanged || startsInlineRun(tag) ||
                       (tag->prev && !tag->prev->isText && tag->prev->style.displayOuter == DISPLAY_OUTER_BLOCK);

    if (*parentChanged)
    {
        moveToBlockParent(siblings, node);
        *parentChanged = 0;
    }

    LayoutNode *sibling = needsWrapper ? wrapInlineNode(tab, node) : node;
    if (!sibling)
        return 0;

    if (siblings->last)
        siblings->last->next = sibling;
    attachSibling(siblings, sibling);

    if (needsWrapper)
    {
        siblings->parent = sibling;
        siblings->last = node;
    }

    node->child = createLayoutTree(tab, tag->child, node, parentChanged);
    return 1;
}

static LayoutNode *createLayoutTree(Tab *tab, TagNode *root, LayoutNode *parent,
                                   int *parentChanged)
{
    LayoutSiblings siblings = {.parent = parent, .returnLayout = 1};
    for (TagNode *tag = root; tag; tag = tag->next)
    {
        if (tag->style.displayOuter == DISPLAY_OUTER_NONE)
            continue;

        LayoutNode *node = allocateLayoutNode(tab);
        if (!node)
            break;
        node->parent = siblings.parent;
        node->prev = siblings.last;
        node->tag = tag;

        if (tag->isText)
        {
            if (!appendTextLayout(tab, &siblings, node, parentChanged))
                break;
        }
        else if (tag->style.displayOuter == DISPLAY_OUTER_BLOCK)
        {
            appendBlockLayout(tab, &siblings, node, parentChanged);
        }
        else if (tag->style.displayOuter == DISPLAY_OUTER_INLINE)
        {
            if (!appendInlineLayout(tab, &siblings, node, parentChanged))
                break;
        }
    }

    return siblings.returnLayout ? siblings.first : nullptr;
}

void buildLayout(Tab *tab)
{
    double width = 0, height = 0;
    int parentChanged = 0;
    tab->LAYOUT = createLayoutTree(tab, tab->DOM, nullptr, &parentChanged);
    BFCLayout(tab->LAYOUT, 0, 0, &width, &height, 0, 0);
    tab->MAXHEIGHT = tab->LAYOUT ? tab->LAYOUT->layout.h : 0;
}

/* nodes themselves are pool-allocated (allocateLayoutNode) and are
   reclaimed wholesale when the tab's pool is destroyed; this only
   releases the plain-heap LineNode/PositionedWord chains hanging off
   each node, which the pool does not own. */
void freeLayout(LayoutNode *nodes)
{
    while (nodes)
    {
        LayoutNode *next = nodes->nextAllocation;
        clearLayoutLines(nodes);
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

    if (root->type == 2)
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
                strncat(words, word->word->content, sizeof(words) - strlen(words) - 1);
                word = word->next;
            }
            DBJ_LOG("%s", words);
            line = line->next;
        }
    }
    else if (root->tag && root->tag->name)
        DBJ_LOG("%s%s <%.1f %.1f %.1f %.1f>", indent, root->tag->name, root->layout.x, root->layout.y, root->layout.w, root->layout.h);
    else if (root->tag && root->tag->isText)
        DBJ_LOG("%s<Text: %.*s>", indent, 10, root->tag->content);
    else
        DBJ_LOG("%s<nullptr>", indent);
    printLayoutTree(root->child, off + 1);
    printLayoutTree(root->next, off);
}
