#include "HTML/dom_node.h"
#include "CSS/parser.h"

#include <dbj_alloc.h>

#include <stdlib.h>
#include <strings.h>

static void addRule(dom_node *tag, const CSSBlockNode *rule, ContentNode **tail,
                    CSSBlockNode **level)
{
    ContentNode *style = DBJ_MALLOC(sizeof(*style));
    if (!style)
        return;
    style->content = rule->content;
    style->len = rule->length;
    style->next = nullptr;
    if (*tail)
        (*tail)->next = style;
    else
        tag->element.styleContentNodes = style;
    *tail = style;

    for (const CSSBlockNode *child = rule->child; child; child = child->next)
    {
        CSSBlockNode *entry = DBJ_MALLOC(sizeof(*entry));
        if (!entry)
            return;
        *entry = *child;
        entry->next = *level;
        *level = entry;
    }
}

void applyCSOMtoDOM(dom_node *DOM, CSSBlockNode *CSSOM)
{
    if (!CSSOM)
        return;

    for (dom_node *node = DOM; node; node = node->next)
    {
        /* A DOM_TEXT node has no .element arm to match against -- same reasoning as
           parseStyle()'s own kind check (src/CSS/style.c): the old TagNode-based code
           skipped text nodes here too, just by node->name/->classes/->attr_id always
           being null for one, not by an explicit check. */
        ContentNode *tail = node->kind == DOM_ELEMENT ? node->element.styleContentNodes : nullptr;
        CSSBlockNode *level = CSSOM;

        if (node->kind == DOM_ELEMENT)
        {
            const dom_attr *classAttr = dom_attr_find(node->element.attrs, "class");
            const dom_attr *idAttr = dom_attr_find(node->element.attrs, "id");
            for (CSSBlockNode *rule = CSSOM; rule; rule = rule->next)
            {
                if (rule->name && slice_is(node->element.name, rule->name))
                    addRule(node, rule, &tail, &level);

                if (classAttr && rule->name && rule->name[0] == '.' &&
                    slice_has_word(classAttr->value, rule->name + 1))
                    addRule(node, rule, &tail, &level);

                if (idAttr && rule->name && rule->name[0] == '#' &&
                    slice_is(idAttr->value, rule->name + 1))
                    addRule(node, rule, &tail, &level);
            }
        }

        applyCSOMtoDOM(node->first, level);

        while (level != CSSOM)
        {
            CSSBlockNode *entry = level;
            level = entry->next;
            DBJ_FREE(entry);
        }
    }
}
