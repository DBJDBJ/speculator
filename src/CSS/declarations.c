#include "CSS/style.h"
#include "CSS/values.h"
#include "HTML/dom_node.h"
#include "utils/dbj_browser_log.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* One to four lengths, for the sides of a box. False, setting nothing, if one of
   them cannot be read. */
static bool applyBoxShorthand(const char *value, CSSLength *top, CSSLength *right,
                              CSSLength *bottom, CSSLength *left)
{
    constexpr int boxShorthandSides = 4;

    CSSLength values[boxShorthandSides];
    int count = 0;
    const char *cursor = value;
    while (*cursor && count < boxShorthandSides)
    {
        if (isspace((unsigned char)*cursor))
        {
            cursor++;
            continue;
        }
        const char *end = css_value_part_end(cursor);
        char part[cssValueSize];
        size_t length = (size_t)(end - cursor);
        if (length >= sizeof(part))
            return false;
        memcpy(part, cursor, length);
        part[length] = '\0';
        if (!css_length_read(part, &values[count]))
            return false;
        count++;
        cursor = end;
    }
    if (count == 0)
        return false;

    /* A side not given is the same as the one opposite; with only one, as that one. */
    *top = values[0];
    *right = count > 1 ? values[1] : *top;
    *bottom = count > 2 ? values[2] : *top;
    *left = count > 3 ? values[3] : *right;
    return true;
}

static void applyDeclaration(dom_node *tag, const char *key, char *value)
{
    CSSLength length;
    if (!css_length_read(value, &length))
        return;
    if (!strcasecmp(key, "width"))
    {
        tag->style.width = length;
        tag->style.fitContent = length.unit == CSS_FIT_CONTENT || length.unit == CSS_MAX_CONTENT;
    }
    else if (!strcasecmp(key, "height"))
        tag->style.height = length;
    else if (!strcasecmp(key, "max-width"))
        tag->style.maxWidth = length;
    else if (!strcasecmp(key, "max-height"))
        tag->style.maxHeight = length;
    else if (!strcasecmp(key, "margin"))
        applyBoxShorthand(value, &tag->style.margintop, &tag->style.marginright,
                          &tag->style.marginbottom, &tag->style.marginleft);
    else if (!strcasecmp(key, "margin-top"))
        tag->style.margintop = length;
    else if (!strcasecmp(key, "margin-right"))
        tag->style.marginright = length;
    else if (!strcasecmp(key, "margin-bottom"))
        tag->style.marginbottom = length;
    else if (!strcasecmp(key, "margin-left"))
        tag->style.marginleft = length;
    else if (!strcasecmp(key, "padding"))
        applyBoxShorthand(value, &tag->style.paddingtop, &tag->style.paddingright,
                          &tag->style.paddingbottom, &tag->style.paddingleft);
    else if (!strcasecmp(key, "padding-top"))
        tag->style.paddingtop = length;
    else if (!strcasecmp(key, "padding-right"))
        tag->style.paddingright = length;
    else if (!strcasecmp(key, "padding-bottom"))
        tag->style.paddingbottom = length;
    else if (!strcasecmp(key, "padding-left"))
        tag->style.paddingleft = length;
    else if (!strcasecmp(key, "font-size"))
        tag->style.fontsize = length;
    else if (!strcasecmp(key, "line-height"))
        tag->style.lineheight = length;
    else if (!strcasecmp(key, "font-weight"))
    {
        double weight = !strcasecmp(value, "bold") ? 700 :
                        !strcasecmp(value, "normal") ? 400 : strtod(value, nullptr);
        tag->style.fontweight = makeCSSLength(weight, CSS_PX);
    }
    else if (!strcasecmp(key, "text-align"))
    {
        double alignment = !strcasecmp(value, "center") ? 1 :
                           !strcasecmp(value, "right") ? 2 : 0;
        tag->style.textalign = makeCSSLength(alignment, CSS_PX);
    }
    else if (!strcasecmp(key, "border-radius"))
        tag->style.borderRadius = length;
    else if (!strcasecmp(key, "border") || !strcasecmp(key, "border-top") ||
             !strcasecmp(key, "border-right") || !strcasecmp(key, "border-bottom") ||
             !strcasecmp(key, "border-left"))
    {
        if (length.unit == CSS_AUTO)
            length = makeCSSLength(1, CSS_PX);
        if (!strcasecmp(key, "border"))
            tag->style.border = length;
        else if (!strcasecmp(key, "border-top"))
            tag->style.bordertop = length;
        else if (!strcasecmp(key, "border-right"))
            tag->style.borderright = length;
        else if (!strcasecmp(key, "border-bottom"))
            tag->style.borderbottom = length;
        else
            tag->style.borderleft = length;
    }
    else if (!strcasecmp(key, "display"))
    {
        if (!strcasecmp(value, "flex"))
        {
            tag->style.displayInner = DISPLAY_INNER_FLEX;
            tag->style.displayOuter = DISPLAY_OUTER_BLOCK;
        }
        else if (!strcasecmp(value, "block"))
        {
            tag->style.displayInner = DISPLAY_INNER_FLOW;
            tag->style.displayOuter = DISPLAY_OUTER_BLOCK;
        }
        else if (!strcasecmp(value, "inline"))
        {
            tag->style.displayInner = DISPLAY_INNER_FLOW;
            tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        }
        else if (!strcasecmp(value, "none"))
            tag->style.displayOuter = DISPLAY_OUTER_NONE;
    }
    else if (!strcasecmp(key, "gap"))
        tag->style.gap = length;
    else if (!strcasecmp(key, "flex-direction"))
        tag->style.flexDirection = !strcasecmp(value, "column");
    else if (!strcasecmp(key, "flex-wrap"))
        tag->style.flexWrap = !strcasecmp(value, "wrap");
    else if (!strcasecmp(key, "align-items"))
        tag->style.alignItems = !strcasecmp(value, "center") ? 2 :
                                !strcasecmp(value, "flex-start") ? 1 : 0;
    else if (!strcasecmp(key, "color") || !strcasecmp(key, "background"))
    {
        int r = -1, g = 0, b = 0, a = 255;
        parseColor(value, 0, (int)strlen(value), &r, &g, &b, &a);
        if (r < 0) // No recognized color was parsed.
            return;
        if (!strcasecmp(key, "color"))
            tag->style.color = (SDL_Color){r, g, b, a};
        else
            tag->style.background = (SDL_Color){r, g, b, a};
    }
}

/* If the value at content[start..end) ends in "!important", returns where the
   value itself ends; otherwise -1. */
static int importantValueEnd(const char *content, int start, int end)
{
    constexpr int wordLength = sizeof("important") - 1;
    int cut = end - wordLength;
    if (cut <= start || strncasecmp(content + cut, "important", wordLength))
        return -1;
    while (cut > start && isspace((unsigned char)content[cut - 1]))
        cut--;
    if (cut == start || content[cut - 1] != '!')
        return -1;
    cut--;
    while (cut > start && isspace((unsigned char)content[cut - 1]))
        cut--;
    return cut;
}

void parseCSSProperties(dom_node *tag, const char *content, int ind, int len, css_pass pass)
{
    if (!tag || !content || len <= 0)
        return;

    int end = ind + len;
    while (ind < end)
    {
        while (ind < end && (isspace((unsigned char)content[ind]) || content[ind] == ';'))
            ind++;
        int keyStart = ind;
        while (ind < end && content[ind] != ':' && content[ind] != ';')
            ind++;
        if (ind >= end || content[ind] != ':')
        {
            while (ind < end && content[ind] != ';')
                ind++;
            continue;
        }

        int keyEnd = ind++;
        while (keyStart < keyEnd && isspace((unsigned char)content[keyStart]))
            keyStart++;
        while (keyEnd > keyStart && isspace((unsigned char)content[keyEnd - 1]))
            keyEnd--;
        int valueStart = ind;
        while (ind < end && content[ind] != ';')
            ind++;
        int valueEnd = ind;
        while (valueStart < valueEnd && isspace((unsigned char)content[valueStart]))
            valueStart++;
        while (valueEnd > valueStart && isspace((unsigned char)content[valueEnd - 1]))
            valueEnd--;

        bool custom = keyEnd - keyStart > 2 && !strncmp(content + keyStart, "--", 2);
        int importantEnd = importantValueEnd(content, valueStart, valueEnd);
        if (custom != pass.custom || (importantEnd >= 0) != pass.important)
            continue; /* another pass applies it */
        if (pass.important)
            valueEnd = importantEnd;

        dbj_str_slice valueText = slice_make((size_t)(valueEnd - valueStart), content + valueStart);
        if (custom)
        {
            dbj_str_slice name = slice_make((size_t)(keyEnd - keyStart), content + keyStart);
            if (!css_custom_property_set(tag, name, valueText))
            {
                DBJ_FATAL_LOG("Out of memory: parseCSSProperties: css_custom_property_set failed");
                exit(1);
            }
            continue;
        }

        char key[100];
        size_t keyLength = (size_t)(keyEnd - keyStart);
        if (keyLength >= sizeof(key))
            keyLength = sizeof(key) - 1;
        memcpy(key, content + keyStart, keyLength);
        key[keyLength] = '\0';

        char value[cssValueSize];
        if (css_value_expand(tag, valueText, value))
            applyDeclaration(tag, key, value);

        if (ind < end && content[ind] == ';')
            ind++;
    }
}
