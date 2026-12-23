#include "CSS/utils.h"
#include "utils/dbj_browser_log.h"

#include <string.h>

void printParsedStyles(CSSBlockNode *l, int offset)
{
    if (!l)
        return;
    CSSBlockNode *node = l;
    while (node)
    {
        char indent[64];
        int indentLen = offset < 31 ? offset : 31;
        memset(indent, ' ', indentLen * 2);
        indent[indentLen * 2] = '\0';

        if (node && node->name)
            DBJ_LOG("%s%s", indent, node->name);
        if (node->content && node->length)
            DBJ_LOG("%s  -> %.*s", indent, node->length, node->content);

        printParsedStyles(node->child, offset + 1);

        node = node->next;
    }
}

