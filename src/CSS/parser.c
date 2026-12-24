#include "CSS/parser.h"
#include "utils/dbj_tab_pool.h"

#include <dbj_defer.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Explicit DBJ_MAKERESULT_IMPL, not the DBJ_MAKERESULT_IMPLEMENTATION
   flag -- see the comment in src/utils/hashmap.c for why. */
DBJ_MAKERESULT_IMPL(CSSBlockNodePtr);

static int pushGroupHead(CSSBlockNode ***heads, int *count, int *cap, CSSBlockNode *node)
{
    if (*count >= *cap)
    {
        int newCap = *cap ? *cap * 2 : 4;
        CSSBlockNode **grown = realloc(*heads, newCap * sizeof(CSSBlockNode *));
        if (!grown)
            return 0;
        *heads = grown;
        *cap = newCap;
    }
    (*heads)[(*count)++] = node;
    return 1;
}

CSSBlockNodePtrResult parseFromStyle(const char *source)
{
    if (!source)
        return CSSBlockNodePtr_make_err_coded(__func__, "null source", CSS_PARSER_ERR_NULL_SOURCE);

    int i = 0;
    int skip = 0;
    int bracedepth = 0;
    size_t len = strlen(source);

    int currentWordLen = 10;
    int currentWordIndex = 0;
    char *currentWord = malloc(currentWordLen + 1);
    if (!currentWord)
        return CSSBlockNodePtr_make_err_coded(__func__, "failed to allocate currentWord", CSS_PARSER_ERR_ALLOC_FAILED);
    defer { free(currentWord); }
    currentWord[currentWordIndex] = '\0';

    CSSBlockNode *list = nullptr;
    int ok = 0;
    defer { if (!ok) freeCSS(list); }
    CSSBlockNode *listTail = nullptr;

    int newLine = 1;
    CSSBlockNode *lineTail = nullptr;

    int currentStart = 0;

    int isComment = 0;

    // Comma-separated selectors (e.g. "h1, h2 {}") each need the same
    // declaration block, so every top-level selector finalized since the
    // last '}' is tracked here and stamped with content/length together.
    CSSBlockNode **groupHeads = nullptr;
    defer { free(groupHeads); }
    int groupHeadCount = 0;
    int groupHeadCap = 0;
    while (i <= len)
    {
        char cc = source[i];
        if (cc == '\n' || cc == '\t' || (cc == ' ' && source[i + 1] == ' ') || (cc == ' ' && source[i + 1] == '{') || (i > 0 && cc == ' ' && source[i - 1] == '\n') || (i > 0 && cc == ' ' && source[i + 1] == '\n'))
        {
            i++;
            continue;
        }

        if (isComment)
        {
            if (cc == '*' && source[i + 1] == '/')
            {
                isComment = 0;
                i += 2;
                continue;
            }
            i++;
            continue;
        }

        if (cc == '/' && source[i + 1] == '*')
        {
            isComment = 1;
            i += 2;
            continue;
        }

        if (!skip && (cc == ' ' || cc == '{' || cc == ','))
        {
            if ((cc == ' ' || cc == ',') && !currentWordIndex)
            {
                if (cc == ',')
                    newLine = 1;
                i++;
                continue;
            }
            CSSBlockNode *temp = calloc(1, sizeof(CSSBlockNode));
            currentWord[currentWordIndex] = '\0';
            if (!temp)
                goto failed;
            int tempOk = 0;
            defer { if (!tempOk) free(temp); }
            temp->name = strdup(currentWord);
            if (!temp->name)
                goto failed;
            tempOk = 1;

            currentWordIndex = 0;
            currentWord[0] = '\0';

            if (!newLine)
            {
                lineTail->child = temp;
                lineTail = temp;
            }
            else
            {
                lineTail = temp;

                if (listTail)
                    listTail->next = temp;
                listTail = temp;

                newLine = 0;

                if (!pushGroupHead(&groupHeads, &groupHeadCount, &groupHeadCap, temp))
                    goto failed;
            }

            if (!list)
                list = temp;

            if (cc == ',')
            {
                newLine = 1;
            }

            if (cc == '{')
            {
                if (!skip)
                {
                    lineTail->content = (char *)(source + i + 1);
                    skip = 1;
                    currentStart = i;
                    for (int g = 0; g < groupHeadCount; g++)
                        groupHeads[g]->content = lineTail->content;
                }
                else
                    bracedepth++;
            }

            i++;
            continue;
        }

        if (skip && cc == '{')
        {
            bracedepth++;
        }

        if (cc == '}')
        {
            if (skip)
            {
                if (bracedepth > 0)
                {
                    bracedepth--;
                }
                else
                {
                    skip = 0;
                    newLine = 1;
                    lineTail->length = i - currentStart - 1;
                    for (int g = 0; g < groupHeadCount; g++)
                        groupHeads[g]->length = lineTail->length;
                    groupHeadCount = 0;
                }
            }

            i++;
            continue;
        }

        if (!skip)
        {
            if (currentWordIndex >= currentWordLen)
            {
                currentWordLen *= 2;
                char *str = realloc(currentWord, currentWordLen + 1);
                if (!str)
                    goto failed;
                currentWord = str;
            }
            currentWord[currentWordIndex++] = cc;
            currentWord[currentWordIndex] = '\0';
        }

        i++;
        continue;
    }

    ok = 1;
    return CSSBlockNodePtr_make_ok(list);

failed:
    return CSSBlockNodePtr_make_err_coded(__func__, "failed to allocate CSS parse storage", CSS_PARSER_ERR_ALLOC_FAILED);
}

CSSBlockNode *insertToCSS(CSSBlockNode *final, CSSBlockNode *current, dbj_tlsf_pool *pool)
{

    CSSBlockNode *node = current;

    while (node)
    {

        CSSBlockNode *child = node;
        CSSBlockNode *listParent = nullptr;
        CSSBlockNode *list = final;

        while (child)
        {
            if (child->name)
            {

                CSSBlockNode *temp = tabCalloc(pool, 1, sizeof(*temp));
                if (!temp)
                    return final;
                int tempOk = 0;
                defer { if (!tempOk) tabFree(pool, temp); }
                temp->name = tabStrdup(pool, child->name);
                if (!temp->name)
                    return final;
                tempOk = 1;
                temp->length = child->length;
                if (child->content && child->length)
                    temp->content = child->content;
                temp->next = nullptr;
                temp->child = nullptr;

                if (!final)
                {
                    final = temp;
                    list = final;

                    listParent = list;
                    list = nullptr;

                    child = child->child;
                    continue;
                }

                if (!list)
                {
                    listParent->child = temp;
                    list = temp;

                    listParent = list;
                    list = nullptr;

                    child = child->child;
                    continue;
                }

                CSSBlockNode *i = list;

                int found = 0;
                while (i->next)
                {
                    if (!strcasecmp(i->name, child->name))
                    {
                        found = 1;
                        list = i;
                        break;
                    }
                    i = i->next;
                }

                if (!strcasecmp(i->name, child->name))
                {
                    found = 1;
                    list = i;
                }

                if (found)
                {
                    if (temp->content && temp->length)
                    {
                        list->content = temp->content;
                        list->length = temp->length;
                    }

                    tabFree(pool, temp->name);
                    tabFree(pool, temp);
                    listParent = list;
                    list = list->child;
                }
                else
                {
                    i->next = temp;
                    listParent = temp;
                    list = nullptr;
                }
            }
            child = child->child;
        }
        node = node->next;
    }

    return final;
}

void freeCSS(CSSBlockNode *rules)
{
    while (rules)
    {
        CSSBlockNode *next = rules->next;
        freeCSS(rules->child);
        free(rules->name);
        free(rules);
        rules = next;
    }
}
