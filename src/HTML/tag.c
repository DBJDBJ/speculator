#include "HTML/parser.h"
#include "utils/dbj_browser_log.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <stdlib.h>
#include <SDL2/SDL_stdinc.h>

static void appendClasses(TagNode *tag, const char *value, int length)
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

        ContentNode *entry = DBJ_MALLOC(sizeof(*entry));
        if (!entry)
            return;
        int entryOk = 0;
        defer { if (!entryOk) DBJ_FREE(entry); }
        entry->len = i - start;
        entry->content = DBJ_STRNDUP(value + start, entry->len);
        if (!entry->content)
            return;
        entryOk = 1;
        entry->next = tag->classes;
        tag->classes = entry;
    }
}

void parseTag(TagNode *tag)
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
    tag->name = DBJ_STRNDUP(start, length);

    if (!tag->content[0] || tag->content[0] == '>')
        return;

    int ind = 0;
    int vLen = 64;
    int vInd = 0;
    char *v = DBJ_MALLOC(vLen);

    if (!v)
        return;
    defer { DBJ_FREE(v); }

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
                char *vr = DBJ_REALLOC(v, vLen);
                if (!vr)
                    return;
                v = vr;
            }
            v[vInd++] = tag->content[ind];
            ind++;
        }

        v[vInd] = '\0';

        char *attrName = SDL_strdup(v);
        int attrOwned = 0;
        defer { if (!attrOwned) SDL_free(attrName); }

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
                    char *vr = DBJ_REALLOC(v, vLen);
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

        char *attrValue = SDL_strdup(v);
        defer { if (!attrOwned) SDL_free(attrValue); }

        if (!tag->attributes)
        {
            HashMapPtrResult hashmapResult = createHashmap();
            if (DBJ_RESULT_IS_FATAL(hashmapResult))
            {
                DBJ_FATAL_LOG("Out of memory: createHashmap failed: %s", hashmapResult.err.message);
                exit(1);
            }
            tag->attributes = hashmapResult.ok.my_value;
        }

        HashEntryPtrResult insertResult = insertIntoHashmap(tag->attributes, attrName, attrValue);
        if (DBJ_RESULT_IS_FATAL(insertResult))
        {
            DBJ_FATAL_LOG("Out of memory: insertIntoHashmap failed: %s", insertResult.err.message);
            exit(1);
        }
        if (DBJ_RESULT_IS_ERR(insertResult))
        {
            DBJ_ERR_LOG("insertIntoHashmap failed: %s", insertResult.err.message);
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
            appendClasses(tag, attrValue, attrLen);
        }
    }
}
