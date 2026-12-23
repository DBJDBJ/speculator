#include "HTML/parser.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_tab_pool.h"

#include <dbj_defer.h>

#include <stdlib.h>

static void appendClasses(TagNode *tag, dbj_tlsf_pool *pool, const char *value, int length)
{
    int i = 0;
    while (i < length)
    {
        while (i < length && value[i] == ' ')
            i++;
        int start = i;
        while (i < length && value[i] != ' ')
            i++;
        if (start == i)
            break;

        ContentNode *entry = tabAlloc(pool, sizeof(*entry));
        if (!entry)
            return;
        int entryOk = 0;
        defer { if (!entryOk) tabFree(pool, entry); }
        entry->len = i - start;
        entry->content = tabStrndup(pool, value + start, entry->len);
        if (!entry->content)
            return;
        entryOk = 1;
        entry->next = tag->classes;
        tag->classes = entry;
    }
}

void parseTag(TagNode *tag, dbj_tlsf_pool *pool)
{
    if (tag->isText)
        return;
    if (tag->isClosing)
    {
        tag->content += 1;
    }
    const char *start = tag->content;
    size_t length = 0;
    while (tag->content[0])
    {
        length++;
        tag->content += 1;
        if (tag->content[0] == ' ' || tag->content[0] == '/' || tag->content[0] == '>')
        {
            tag->content += 1;
            break;
        }
    }
    tag->name = tabStrndup(pool, start, length);

    if (!tag->content[0] || tag->content[0] == '>')
        return;

    int ind = 0;
    int vLen = 64;
    int vInd = 0;
    char *v = malloc(vLen);

    if (!v)
        return;
    defer { free(v); }

    while (tag->content[ind] && tag->content[ind] != '>')
    {
        while (tag->content[ind] && (tag->content[ind] == ' ' || tag->content[ind] == '\n'))
        {
            ind++;
        }

        v[0] = '\0';
        vInd = 0;

        while (tag->content[ind] && tag->content[ind] != '=' && tag->content[ind] != ' ' && tag->content[ind] != '>')
        {
            if (vInd + 1 >= vLen)
            {
                vLen *= 2;
                char *vr = realloc(v, vLen);
                if (!vr)
                    return;
                v = vr;
            }
            v[vInd++] = tag->content[ind];
            ind++;
        }

        v[vInd] = '\0';

        char *attrName = tabStrdup(pool, v);
        int attrOwned = 0;
        defer { if (!attrOwned) tabFree(pool, attrName); }

        v[0] = '\0';
        vInd = 0;

        while (tag->content[ind] && (tag->content[ind] == ' ' || tag->content[ind] == '\n'))
        {
            ind++;
        }

        if (tag->content[ind] && tag->content[ind] == '=')
        {
            ind++;
            while (tag->content[ind] && (tag->content[ind] == ' ' || tag->content[ind] == '\n'))
            {
                ind++;
            }

            char terminator = ' ';

            if (tag->content[ind] && tag->content[ind] == '"')
                terminator = '"';
            else if (tag->content[ind] && tag->content[ind] == '\'')
                terminator = '\'';

            ind++;

            while (tag->content[ind] && tag->content[ind] != terminator)
            {
                if (vInd + 1 >= vLen)
                {
                    vLen *= 2;
                    char *vr = realloc(v, vLen);
                    if (!vr)
                        return;
                    v = vr;
                }
                v[vInd++] = tag->content[ind];
                ind++;
            }

            ind++;
        }

        int attrLen = vInd;
        v[vInd] = '\0';

        char *attrValue = tabStrdup(pool, v);
        defer { if (!attrOwned) tabFree(pool, attrValue); }

        if (!tag->attributes)
        {
            HashMapPtrResult hashmapResult = createHashmap(pool);
            if (dbj_result_is_err(hashmapResult))
            {
                DBJ_ERR_LOG("createHashmap failed: %s", dbj_result_message(HashMapPtr, hashmapResult));
                break;
            }
            tag->attributes = hashmapResult.HashMapPtr_OK.my_value;
        }

        HashEntryPtrResult insertResult = insertIntoHashmap(tag->attributes, pool, attrName, attrValue);
        if (dbj_result_is_err(insertResult))
        {
            DBJ_ERR_LOG("insertIntoHashmap failed: %s", dbj_result_message(HashEntryPtr, insertResult));
            break;
        }
        attrOwned = 1;

        if (vInd > 0 && !strcasecmp(attrName, "href"))
        {
            tag->attr_href = attrValue;
        }

        if (vInd > 0 && !strcasecmp(attrName, "id"))
        {

            tag->attr_id = attrValue;
        }

        if (vInd > 0 && !strcasecmp(attrName, "class"))
        {
            appendClasses(tag, pool, attrValue, attrLen);
        }
    }
}
