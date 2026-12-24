#ifndef HTML_UTILS_H
#define HTML_UTILS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "CSS/parser.h"
#include "HTML/parser.h"

typedef struct Tab Tab;
typedef struct TagNode TagNode;

#define DBJ_IS_VOID_TAG(name_) \
    ((name_) && (!strcmp((name_), "br") || !strcmp((name_), "meta") || !strcmp((name_), "hr") || !strcmp((name_), "img") || !strcmp((name_), "link") || !strcmp((name_), "input") || !strcmp((name_), "area") || !strcmp((name_), "base") || !strcmp((name_), "col") || !strcmp((name_), "embed") || !strcmp((name_), "source") || !strcmp((name_), "track") || !strcmp((name_), "wbr") || !strcmp((name_), "param")) ? 1 : 0)

#ifdef PRINT_LIST_REQUIRED
void printlist(TagNode *list, StyleNode *stylenodes, int x);
#endif // PRINT_LIST_REQUIRED

#endif