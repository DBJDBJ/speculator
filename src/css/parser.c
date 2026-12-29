#include "css/selectors.h"

#include <dbj_alloc.h>

#include <ctype.h>
#include <string.h>
#include <strings.h>

/* Longer than any sane selector; one that is longer is dropped. */
constexpr size_t maxSelectorParts = 32;

static const char *skipSpace(const char *cur, const char *end)
{
    while (cur < end && isspace((unsigned char)*cur))
        cur++;
    return cur;
}

/* cur is at a quote: returns the matching one, or cur itself if there is none,
   so that a stray quote cannot swallow the rest of the stylesheet. */
static const char *closingQuote(const char *cur, const char *end)
{
    for (const char *ptr = cur + 1; ptr < end; ptr++)
    {
        if (*ptr == '\\')
            ptr++;
        else if (*ptr == *cur)
            return ptr;
    }
    return cur;
}

/* The first of the stop characters outside quotes, () and []; end if none. */
static const char *findOutside(const char *cur, const char *end, const char *stops)
{
    int depth = 0;
    for (; cur < end; cur++)
    {
        if (depth == 0 && *cur && strchr(stops, *cur))
            return cur;
        if (*cur == '"' || *cur == '\'')
            cur = closingQuote(cur, end);
        else if (*cur == '(' || *cur == '[')
            depth++;
        else if ((*cur == ')' || *cur == ']') && depth > 0)
            depth--;
    }
    return end;
}

/* cur is just after a '{': returns its matching '}', or end if it is missing. */
static const char *blockEnd(const char *cur, const char *end)
{
    int depth = 0;
    for (; cur < end; cur++)
    {
        if (*cur == '"' || *cur == '\'')
            cur = closingQuote(cur, end);
        else if (*cur == '{')
            depth++;
        else if (*cur == '}' && depth-- == 0)
            return cur;
    }
    return end;
}

/* Reads a name at *cur and moves past it; an empty slice if there is none. */
static dbj_str_slice readName(const char **cur, const char *end)
{
    const char *start = *cur;
    while (*cur < end && (isalnum((unsigned char)**cur) || **cur == '-' || **cur == '_' ||
                          (unsigned char)**cur >= 0x80))
        (*cur)++;
    return slice_make((size_t)(*cur - start), start);
}

/* *cur is just after a '['. Only [name] and [name=value] are supported. */
static bool readAttribute(const char **cur, const char *end, css_part *part)
{
    *cur = skipSpace(*cur, end);
    dbj_str_slice name = readName(cur, end);
    *cur = skipSpace(*cur, end);
    if (!slice_len(name) || *cur >= end)
        return false;

    if (**cur == ']')
    {
        part->kind = CSS_PART_ATTR_PRESENT;
        part->name = name;
        (*cur)++;
        return true;
    }
    if (**cur != '=')
        return false;

    *cur = skipSpace(*cur + 1, end);
    dbj_str_slice value;
    if (*cur < end && (**cur == '"' || **cur == '\''))
    {
        const char *close = closingQuote(*cur, end);
        if (close == *cur)
            return false;
        value = slice_make((size_t)(close - *cur - 1), *cur + 1);
        *cur = close + 1;
    }
    else
    {
        value = readName(cur, end);
        if (!slice_len(value))
            return false;
    }

    *cur = skipSpace(*cur, end);
    if (*cur >= end || **cur != ']')
        return false;
    (*cur)++;
    part->kind = CSS_PART_ATTR_EQUALS;
    part->attr.name = name;
    part->attr.value = value;
    return true;
}

/* Reads one selector into parts. Returns how many it has, or 0 if the selector
   is empty, malformed, or uses anything not supported. */
static size_t readSelector(const char *cur, const char *end,
                           css_part parts[static maxSelectorParts], css_target *target)
{
    size_t count = 0;
    *target = CSS_TARGET_ELEMENT;

    for (;;)
    {
        css_part part = {};
        const char *start = cur;
        cur = skipSpace(cur, end);
        if (cur >= end)
            return count;
        if (count > 0 && cur > start)
            part.join = CSS_JOIN_DESCENDANT;
        if (*cur == '>')
        {
            if (count == 0)
                return 0;
            part.join = CSS_JOIN_CHILD;
            cur = skipSpace(cur + 1, end);
            if (cur >= end)
                return 0;
        }

        /* Nothing may follow a pseudo-element. */
        if (*target != CSS_TARGET_ELEMENT || count == maxSelectorParts)
            return 0;

        bool startsElement = count == 0 || part.join != CSS_JOIN_SAME;
        if (*cur == '*')
        {
            if (!startsElement)
                return 0;
            part.kind = CSS_PART_ANY;
            cur++;
        }
        else if (*cur == '.' || *cur == '#')
        {
            part.kind = *cur == '.' ? CSS_PART_CLASS : CSS_PART_ID;
            cur++;
            part.name = readName(&cur, end);
            if (!slice_len(part.name))
                return 0;
        }
        else if (*cur == '[')
        {
            cur++;
            if (!readAttribute(&cur, end, &part))
                return 0;
        }
        else if (*cur == ':')
        {
            bool twoColons = cur + 1 < end && cur[1] == ':';
            cur += twoColons ? 2 : 1;
            dbj_str_slice name = readName(&cur, end);
            bool before = slice_is(name, "before");

            if (before || slice_is(name, "after")) /* one colon is the old spelling */
            {
                *target = before ? CSS_TARGET_BEFORE : CSS_TARGET_AFTER;
                if (!startsElement)
                    continue;
                part.kind = CSS_PART_ANY; /* "::after" alone means "*::after" */
            }
            else if (twoColons)
                return 0;
            else if (slice_is(name, "root"))
                part.kind = CSS_PART_ROOT;
            else if (slice_is(name, "first-child"))
                part.kind = CSS_PART_FIRST_CHILD;
            else if (slice_is(name, "last-child"))
                part.kind = CSS_PART_LAST_CHILD;
            else
                return 0;
        }
        else
        {
            part.kind = CSS_PART_TAG;
            part.name = readName(&cur, end);
            if (!startsElement || !slice_len(part.name))
                return 0;
        }

        parts[count++] = part;
    }
}

static unsigned specificityOf(size_t count, const css_part parts[static count], css_target target)
{
    constexpr unsigned most = 1023; /* what 10 bits hold */
    unsigned ids = 0, classes = 0, tags = target == CSS_TARGET_ELEMENT ? 0 : 1;
    for (size_t i = 0; i < count; i++)
    {
        switch (parts[i].kind)
        {
        case CSS_PART_ANY:
            break;
        case CSS_PART_TAG:
            tags++;
            break;
        case CSS_PART_CLASS:
        case CSS_PART_ATTR_PRESENT:
        case CSS_PART_ATTR_EQUALS:
        case CSS_PART_ROOT:
        case CSS_PART_FIRST_CHILD:
        case CSS_PART_LAST_CHILD:
            classes++;
            break;
        case CSS_PART_ID:
            ids++;
            break;
        }
    }
    static_assert(maxSelectorParts < most);
    return ids << 20 | classes << 10 | tags;
}

static bool appendRule(css_rule_list *list, size_t count, const css_part parts[static count],
                       css_target target, dbj_str_slice declarations, const css_media *media)
{
    css_rule *rule = DBJ_MALLOC(sizeof(*rule) + count * sizeof(*parts));
    if (!rule)
        return false;
    rule->next = nullptr;
    rule->media = media;
    rule->declarations = declarations;
    rule->target = target;
    rule->specificity = specificityOf(count, parts, target);
    rule->part_count = count;
    memcpy(rule->parts, parts, count * sizeof(*parts));

    if (list->last)
        list->last->next = rule;
    else
        list->first = rule;
    list->last = rule;
    return true;
}

/* Where the condition of an @media rule starts; nullptr if it is another @ rule. */
static const char *mediaCondition(const char *cur, const char *end)
{
    constexpr size_t wordLength = sizeof("@media") - 1;
    if ((size_t)(end - cur) < wordLength || strncasecmp(cur, "@media", wordLength))
        return nullptr;
    cur += wordLength;
    return cur < end && (isalnum((unsigned char)*cur) || *cur == '-') ? nullptr : cur;
}

/* True if the @ rule from cur to end (exclusive, no trailing space trimmed) is @font-face. */
static bool isFontFaceRule(const char *cur, const char *end)
{
    constexpr size_t wordLength = sizeof("@font-face") - 1;
    if ((size_t)(end - cur) < wordLength || strncasecmp(cur, "@font-face", wordLength))
        return false;
    const char *after = cur + wordLength;
    return after >= end || !(isalnum((unsigned char)*after) || *after == '-');
}

/* value with one matching pair of surrounding quotes stripped, if it has one -- so a quoted
   font-family, such as "Lato", compares equal to the same name read off a font-family value
   list, which strips quotes as it tokenizes. */
static dbj_str_slice unquote(dbj_str_slice value)
{
    const char *cur = slice_ptr(value);
    size_t len = slice_len(value);
    if (len >= 2 && (cur[0] == '"' || cur[0] == '\'') && cur[len - 1] == cur[0])
        return slice_make(len - 2, cur + 1);
    return value;
}

/* Pulls font-family and src out of an @font-face block's declarations (the same slice an
   ordinary rule's own declarations already are). Either slice stays empty (len 0) if that
   property is missing -- the caller decides whether that still counts as a usable rule. */
static void readFontFaceDeclarations(dbj_str_slice declarations, dbj_str_slice *family, dbj_str_slice *src)
{
    const char *cur = slice_ptr(declarations);
    const char *end = cur + slice_len(declarations);
    *family = slice_make(0, cur);
    *src = slice_make(0, cur);

    while (cur < end)
    {
        cur = skipSpace(cur, end);
        if (cur < end && *cur == ';')
        {
            cur++;
            continue;
        }
        const char *colon = findOutside(cur, end, ":");
        if (colon >= end)
            break;
        const char *keyEnd = colon;
        while (keyEnd > cur && isspace((unsigned char)keyEnd[-1]))
            keyEnd--;
        dbj_str_slice key = slice_make((size_t)(keyEnd - cur), cur);

        const char *valueStart = skipSpace(colon + 1, end);
        const char *semi = findOutside(valueStart, end, ";");
        const char *valueEnd = semi;
        while (valueEnd > valueStart && isspace((unsigned char)valueEnd[-1]))
            valueEnd--;
        dbj_str_slice value = slice_make((size_t)(valueEnd - valueStart), valueStart);

        if (slice_is(key, "font-family"))
            *family = unquote(value);
        else if (slice_is(key, "src"))
            *src = value;

        cur = semi < end ? semi + 1 : end;
    }
}

/* Adds the rules from cur up to end to list. False when out of memory. */
static bool readRules(const char *cur, const char *end, const css_media *media, int depth, css_rule_list *list)
{
    constexpr int maxMediaDepth = 16; /* @media in @media; what is deeper is dropped */

    for (;;)
    {
        while (cur < end && (isspace((unsigned char)*cur) || *cur == '}' || *cur == ';'))
            cur++;
        if (cur >= end)
            return true;

        bool atRule = *cur == '@';
        const char *open = findOutside(cur, end, atRule ? ";{" : "{");
        if (open >= end)
            return true;
        if (*open == ';') /* an @ rule with no block, such as @import */
        {
            cur = open + 1;
            continue;
        }

        const char *close = blockEnd(open + 1, end);
        const char *condition = atRule ? mediaCondition(cur, open) : nullptr;
        if (condition && depth < maxMediaDepth)
        {
            const css_media *inner = css_media_add(&list->media, slice_make((size_t)(open - condition), condition), media);
            if (!inner || !readRules(open + 1, close, inner, depth + 1, list))
                return false;
        }

        dbj_str_slice declarations = slice_make((size_t)(close - open - 1), open + 1);
        if (atRule && !condition && isFontFaceRule(cur, open))
        {
            dbj_str_slice family, src;
            readFontFaceDeclarations(declarations, &family, &src);
            if (slice_len(family) && slice_len(src) && !css_font_face_add(&list->fontFaces, family, src))
                return false;
        }
        while (!atRule && cur < open)
        {
            const char *comma = findOutside(cur, open, ",");
            css_part parts[maxSelectorParts];
            css_target target;
            size_t count = readSelector(cur, comma, parts, &target);
            if (count && !appendRule(list, count, parts, target, declarations, media))
                return false;
            cur = comma + 1;
        }
        cur = close < end ? close + 1 : end;
    }
}

css_rules_result css_rules_parse(size_t len, const char text[static len], dbj_str_slice media)
{
    css_rule_list list = {};
    const css_media *whole = slice_len(media) ? css_media_add(&list.media, media, nullptr) : nullptr;
    if ((slice_len(media) && !whole) || !readRules(text, text + len, whole, 0, &list))
    {
        css_rules_free(list.first);
        css_media_free(list.media.first);
        css_font_face_free(list.fontFaces.first);
        return DBJ_RESULT_FATAL(CssRules, CSS_RULES_ERR_ALLOC_FAILED, __func__,
                                "failed to allocate a CSS rule");
    }
    return DBJ_RESULT_OK(CssRules, list);
}

void css_rules_free(css_rule *rules)
{
    while (rules)
    {
        css_rule *next = rules->next;
        DBJ_FREE(rules);
        rules = next;
    }
}
