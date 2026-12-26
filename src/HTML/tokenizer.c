#include "HTML/tokenizer.h"
#include "utils/dbj_config.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int appendToken(ItemNode **head, ItemNode **tail, const char *content,
                       int isText, int isClosing)
{
    ItemNode *token = DBJ_CALLOC(1, sizeof(*token));
    if (!token)
        return 0;
    int ok = 0;
    defer { if (!ok) DBJ_FREE(token); }

    token->content = DBJ_STRDUP(content);
    if (!token->content)
        return 0;
    ok = 1;

    token->isText = isText;
    token->isClosing = isClosing;
    if (*tail)
        (*tail)->next = token;
    else
        *head = token;
    *tail = token;
    return 1;
}

void freeTokens(ItemNode *tokens)
{
    while (tokens)
    {
        ItemNode *next = tokens->next;
        DBJ_FREE(tokens->content);
        DBJ_FREE(tokens);
        tokens = next;
    }
}

ItemNodePtrResult tokenizeHTML(const char *file_content)
{
    int i = 0;
    size_t length = strlen(file_content);
    ItemNode *tokens = nullptr;
    int ok = 0;
    defer { if (!ok) freeTokens(tokens); }
    ItemNode *lastToken = nullptr;

    int isTag = 0;
    int currentTextLen = 10;
    int currentTextIndex = 0;
    char *currentText = DBJ_MALLOC(currentTextLen + 1);
    if (!currentText)
        return DBJ_RESULT_FATAL(ItemNodePtr, TOKENIZER_ERR_ALLOC_FAILED, __func__, "failed to allocate currentText");
    defer { DBJ_FREE(currentText); }

    currentText[currentTextIndex] = '\0';

    int currentTagLen = 10;
    int currentTagIndex = 0;
    char *currentTagText = DBJ_MALLOC(currentTagLen + 1);
    if (!currentTagText)
        return DBJ_RESULT_FATAL(ItemNodePtr, TOKENIZER_ERR_ALLOC_FAILED, __func__, "failed to allocate currentTagText");
    defer { DBJ_FREE(currentTagText); }

    currentTagText[currentTagIndex] = '\0';

    int isComment = 0;
    int isScript = 0;

    while (file_content[i] != '\0')
    {
        char cc = file_content[i];
        if (cc == '\n' || cc == '\t' || cc == ' ')
        {
            while (file_content[i] == '\n' || file_content[i] == '\t' || file_content[i] == ' ')
                i += 1;

            if (!isComment && !isScript)
            {
                if (!isTag)
                {
                    if (currentTextIndex > 0 && currentText[currentTextIndex - 1] != ' ')
                    {
                        if (currentTextIndex >= currentTextLen - 1)
                        {
                            currentTextLen *= 2;
                            char *newText = DBJ_REALLOC(currentText, currentTextLen + 1);
                            if (!newText)
                                goto failed;
                            currentText = newText;
                        }
                        currentText[currentTextIndex++] = ' ';
                        currentText[currentTextIndex] = '\0';
                    }
                }
                else
                {
                    if (currentTagIndex > 0 && currentTagText[currentTagIndex - 1] != ' ')
                    {
                        if (currentTagIndex >= currentTagLen - 1)
                        {
                            currentTagLen *= 2;
                            char *newText = DBJ_REALLOC(currentTagText, currentTagLen + 1);
                            if (!newText)
                                goto failed;
                            currentTagText = newText;
                        }
                        currentTagText[currentTagIndex++] = ' ';
                        currentTagText[currentTagIndex] = '\0';
                    }
                }
            }
            continue;
        }

        if (isComment)
        {
            if (i + 2 < length && cc == '-' && file_content[i + 1] == '-' && file_content[i + 2] == '>')
            {
                isComment = 0;
                i += 3;
                continue;
            }
            i++;
            continue;
        }

        if (i + 3 < length && cc == '<' && file_content[i + 1] == '!' && file_content[i + 2] == '-' && file_content[i + 3] == '-')
        {
            isComment = 1;
            i += 4;
            continue;
        }

        if (isScript)
        {
            if (i + 8 < length && cc == '<' && file_content[i + 1] == '/' && file_content[i + 2] == 's' && file_content[i + 3] == 'c' && file_content[i + 4] == 'r' && file_content[i + 5] == 'i' && file_content[i + 6] == 'p' && file_content[i + 7] == 't' && file_content[i + 8] == '>')
            {
                isScript = 0;
                continue;
            }
            i++;
            continue;
        }

        if (cc == '<' && file_content[i + 1] != '<' && file_content[i + 1] != ' ')
        {
            isTag = 1;
            i += 1;
            if (currentTextIndex && !appendToken(&tokens, &lastToken, currentText, 1, 0))
                goto failed;

            currentText[0] = '\0';
            currentTextIndex = 0;
            continue;
        }

        if (cc == '>' && i > 0 && file_content[i - 1] != '>' && isTag)
        {

            isTag = 0;

            int closing = currentTagText[0] == '/';
            if (!appendToken(&tokens, &lastToken, currentTagText, 0, closing))
                goto failed;
            if (!closing && !dbj_config.script_content_parsing && !strncasecmp(currentTagText, "script", 6))
                isScript = 1;

            currentTagText[0] = '\0';
            currentTagIndex = 0;
            i += 1;
            continue;
        }

        if (currentTextIndex >= currentTextLen - 1)
        {
            currentTextLen *= 2;
            char *newText = DBJ_REALLOC(currentText, currentTextLen + 1);
            if (!newText)
            {
                goto failed;
            }
            currentText = newText;
        }

        if (currentTagIndex >= currentTagLen - 1)
        {
            currentTagLen *= 2;
            char *newText = DBJ_REALLOC(currentTagText, currentTagLen + 1);

            if (!newText)
            {
                goto failed;
            }

            currentTagText = newText;
        }

        if (!isTag)
        {
            currentText[currentTextIndex++] = cc;
            currentText[currentTextIndex] = '\0';
        }
        else
        {
            currentTagText[currentTagIndex++] = cc;
            currentTagText[currentTagIndex] = '\0';
        }

        i++;
    }

    ok = 1;
    return DBJ_RESULT_OK(ItemNodePtr, tokens);

failed:
    return DBJ_RESULT_FATAL(ItemNodePtr, TOKENIZER_ERR_ALLOC_FAILED, __func__, "failed to allocate HTML token storage");
}
