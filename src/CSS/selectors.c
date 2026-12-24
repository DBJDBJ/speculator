#include "HTML/parser.h"
#include "utils/dbj_tab_pool.h"

#include <stdlib.h>
#include <strings.h>

static void addRule(TagNode *tag, const CSSBlockNode *rule, ContentNode **tail,
                    CSSBlockNode **level, dbj_tlsf_pool *pool)
{
    ContentNode *style = tabAlloc(pool, sizeof(*style));
    if (!style)
        return;
    style->content = rule->content;
    style->len = rule->length;
    style->next = nullptr;
    if (*tail)
        (*tail)->next = style;
    else
        tag->styleContentNodes = style;
    *tail = style;

    for (const CSSBlockNode *child = rule->child; child; child = child->next)
    {
        CSSBlockNode *entry = malloc(sizeof(*entry));
        if (!entry)
            return;
        *entry = *child;
        entry->next = *level;
        *level = entry;
    }
}

void applyCSOMtoDOM(TagNode *DOM, CSSBlockNode *CSSOM, dbj_tlsf_pool *pool)
{
    if (!CSSOM)
        return;

    for (TagNode *node = DOM; node; node = node->next)
    {
        ContentNode *tail = node->styleContentNodes;
        CSSBlockNode *level = CSSOM;
        for (CSSBlockNode *rule = CSSOM; rule; rule = rule->next)
        {
            if (node->name && rule->name && !strcasecmp(node->name, rule->name))
                addRule(node, rule, &tail, &level, pool);

            for (ContentNode *class = node->classes; class; class = class->next)
            {
                if (class->len && rule->name && rule->name[0] == '.' &&
                    !strcasecmp(class->content, rule->name + 1))
                    addRule(node, rule, &tail, &level, pool);
            }

            if (node->attr_id && rule->name && rule->name[0] == '#' &&
                !strcasecmp(node->attr_id, rule->name + 1))
                addRule(node, rule, &tail, &level, pool);
        }

        applyCSOMtoDOM(node->child, level, pool);

        while (level != CSSOM)
        {
            CSSBlockNode *entry = level;
            level = entry->next;
            free(entry);
        }
    }
}
