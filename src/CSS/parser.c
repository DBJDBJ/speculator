#include "CSS/selectors.h"

#include <dbj_alloc.h>

#include <ctype.h>
#include <string.h>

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
                       css_target target, dbj_str_slice declarations)
{
    css_rule *rule = DBJ_MALLOC(sizeof(*rule) + count * sizeof(*parts));
    if (!rule)
        return false;
    rule->next = nullptr;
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

CssRulesResult css_rules_parse(size_t len, const char text[static len])
{
    css_rule_list list = {};
    const char *cur = text;
    const char *end = text + len;

    for (;;)
    {
        while (cur < end && (isspace((unsigned char)*cur) || *cur == '}' || *cur == ';'))
            cur++;
        if (cur >= end)
            return DBJ_RESULT_OK(CssRules, list);

        bool atRule = *cur == '@';
        const char *open = findOutside(cur, end, atRule ? ";{" : "{");
        if (open >= end)
            return DBJ_RESULT_OK(CssRules, list);
        if (*open == ';') /* an @ rule with no block, such as @import */
        {
            cur = open + 1;
            continue;
        }

        const char *close = blockEnd(open + 1, end);
        dbj_str_slice declarations = slice_make((size_t)(close - open - 1), open + 1);
        while (!atRule && cur < open)
        {
            const char *comma = findOutside(cur, open, ",");
            css_part parts[maxSelectorParts];
            css_target target;
            size_t count = readSelector(cur, comma, parts, &target);
            if (count && !appendRule(&list, count, parts, target, declarations))
            {
                css_rules_free(list.first);
                return DBJ_RESULT_FATAL(CssRules, CSS_RULES_ERR_ALLOC_FAILED, __func__,
                                        "failed to allocate a CSS rule");
            }
            cur = comma + 1;
        }
        cur = close < end ? close + 1 : end;
    }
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
