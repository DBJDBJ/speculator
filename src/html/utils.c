#ifdef PRINT_LIST_REQUIRED

#include "html/utils.h"
#include "utils/dbj_browser_log.h"

#include <string.h>

void printlist(TagNode *list, StyleNode *stylenodes, int x)
{
    if (!list)
        return;
    // if(list->isText) return;
    TagNode *node = list;

    constexpr int indentBufferSize = 64;

    while (node)
    {
        char indent[indentBufferSize];
        int indentLen = x < indentBufferSize - 1 ? x : indentBufferSize - 1;
        memset(indent, ' ', indentLen);
        indent[indentLen] = '\0';

        if (!node->isText)
            DBJ_LOG("%s%s - x: %f y: %f w: %f h: %f", indent, node->name, node->layout.x, node->layout.y, node->layout.w, node->layout.h);
        else if (node->text)
            DBJ_LOG("%s%s %s - x: %f y: %f w: %f h: %f", indent, node->name, node->text->content, node->layout.x, node->layout.y, node->layout.w, node->layout.h);
        else
            DBJ_LOG("%s%s - x: %f y: %f w: %f h: %f", indent, node->name, node->layout.x, node->layout.y, node->layout.w, node->layout.h);
        if (node->child)
            printlist(node->child, nullptr, x + 2);
        node = node->next;
    }

    StyleNode *temp = stylenodes;
    while (temp)
    {
        if (temp->node && temp->node->child)
            DBJ_LOG("%s", temp->node->child->content);
        temp = temp->next;
    }
}

#endif // PRINT_LIST_REQUIRED
