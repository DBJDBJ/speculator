#include "css/media.h"

#include <dbj_alloc.h>

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* More than any sane condition has; queries after that are left out. */
constexpr int maxTests = 64;

[[nodiscard]] static dbj_str_slice trimmed(const char *start, const char *end)
{
    while (start < end && isspace((unsigned char)*start))
        start++;
    while (end > start && isspace((unsigned char)end[-1]))
        end--;
    return slice_make((size_t)(end - start), start);
}

/* A width or height test. False if it is another one, or its length is not supported. */
[[nodiscard]] static bool read_size(dbj_str_slice name, dbj_str_slice value, css_media_test *test)
{
    static const struct { const char *name; bool vertical, largest; } sizes[] = {
        {"min-width", false, false}, {"max-width", false, true},
        {"min-height", true, false}, {"max-height", true, true}};
    static const struct { const char *name; double pixels; } units[] = {{"px", 1}, {"em", 16}, {"rem", 16}};

    char *end;
    double number = strtod(slice_ptr(value), &end);
    const char *stop = slice_ptr(value) + slice_len(value);
    if (end == slice_ptr(value) || end > stop || !isfinite(number))
        return false;

    dbj_str_slice unit = slice_make((size_t)(stop - end), end);
    double pixels = number == 0 && !slice_len(unit) ? 1 : 0;
    for (size_t i = 0; i < sizeof(units) / sizeof(*units); i++)
        if (slice_is(unit, units[i].name))
            pixels = units[i].pixels;
    if (pixels <= 0)
        return false;

    for (size_t i = 0; i < sizeof(sizes) / sizeof(*sizes); i++)
    {
        if (!slice_is(name, sizes[i].name))
            continue;
        test->kind = MEDIA_WINDOW_SIZE;
        test->size.vertical = sizes[i].vertical;
        test->size.largest = sizes[i].largest;
        test->size.pixels = number * pixels;
        return true;
    }
    return false;
}

/* What stands between brackets: a name, or a name and a value. False if not supported. */
[[nodiscard]] static bool read_feature(const char *cur, const char *end, css_media_test *test)
{
    static const struct { const char *name, *value; bool alone; } known[] = {
        {"prefers-color-scheme", "light", true}, {"prefers-reduced-motion", "no-preference", false},
        {"hover", "hover", true}, {"any-hover", "hover", true},
        {"pointer", "fine", true}, {"any-pointer", "fine", true}};

    const char *colon = memchr(cur, ':', (size_t)(end - cur));
    dbj_str_slice name = trimmed(cur, colon ? colon : end);
    dbj_str_slice value = colon ? trimmed(colon + 1, end) : slice_make(0, end);
    for (size_t i = 0; i < sizeof(known) / sizeof(*known); i++)
    {
        if (!slice_is(name, known[i].name))
            continue;
        test->kind = MEDIA_KNOWN;
        test->known = colon ? slice_is(value, known[i].value) : known[i].alone;
        return true;
    }
    return slice_len(value) && read_size(name, value, test);
}

/* The ')' that belongs to the '(' at cur, or end. */
[[nodiscard]] static const char *bracket_end(const char *cur, const char *end)
{
    int depth = 0;
    for (; cur < end; cur++)
    {
        depth += (*cur == '(') - (*cur == ')');
        if (!depth)
            return cur;
    }
    return end;
}

/* Such as: only screen and (max-width: 600px). Returns the number of tests, 0 if the query
   is not supported. */
[[nodiscard]] static int read_query(const char *cur, const char *end, int room, css_media_test tests[static room])
{
    int count = 0;
    bool negated = false, begun = false, wanted = true; /* a test is wanted, not an "and" */
    while (cur < end)
    {
        if (isspace((unsigned char)*cur))
        {
            cur++;
            continue;
        }
        const char *start = cur;
        css_media_test test = {.startsQuery = count == 0};
        if (*cur == '(')
        {
            const char *close = bracket_end(cur, end);
            if (close == end || !read_feature(cur + 1, close, &test))
                return 0;
            cur = close + 1;
        }
        else
        {
            while (cur < end && (isalnum((unsigned char)*cur) || *cur == '-'))
                cur++;
            dbj_str_slice word = slice_make((size_t)(cur - start), start);
            if (slice_is(word, "and") && !wanted)
            {
                wanted = true;
                continue;
            }
            bool turned = slice_is(word, "not");
            if (!begun && (turned || slice_is(word, "only")))
            {
                begun = true;
                negated = turned;
                continue;
            }
            /* a kind of screen or paper, which only comes first */
            if (!slice_len(word) || count || turned || slice_is(word, "only") || slice_is(word, "and") || slice_is(word, "or"))
                return 0;
            test.known = slice_is(word, "screen") || slice_is(word, "all");
        }
        if (!wanted || count == room)
            return 0;
        tests[count++] = test;
        begun = true;
        wanted = false;
    }
    if (wanted)
        return 0;
    tests[0].negated = negated;
    return count;
}

const css_media *css_media_add(css_media_list *list, dbj_str_slice text, const css_media *outer)
{
    css_media_test tests[maxTests];
    int count = 0;
    text = trimmed(slice_ptr(text), slice_ptr(text) + slice_len(text));
    const char *end = slice_ptr(text) + slice_len(text);
    for (const char *cur = slice_ptr(text); slice_len(text) && cur <= end && count < maxTests;)
    {
        const char *comma = cur;
        while (comma < end && *comma != ',')
            comma = *comma == '(' ? bracket_end(comma, end) : comma + 1;
        int added = read_query(cur, comma, maxTests - count, tests + count);
        if (!added)
            tests[count] = (css_media_test){.kind = MEDIA_KNOWN, .startsQuery = true};
        count += added ? added : 1;
        cur = comma + 1;
    }

    size_t size = (size_t)count * sizeof(*tests);
    css_media *media = DBJ_MALLOC(sizeof(*media) + size);
    if (!media)
        return nullptr;
    *media = (css_media){.outer = outer, .count = count};
    memcpy(media->tests, tests, size);
    if (list->last)
        list->last->next = media;
    else
        list->first = media;
    list->last = media;
    return media;
}

[[nodiscard]] static bool test_holds(const css_media_test *test, double width, double height)
{
    switch (test->kind)
    {
    case MEDIA_KNOWN:
        return test->known;
    case MEDIA_WINDOW_SIZE:
    {
        double size = test->size.vertical ? height : width;
        return test->size.largest ? size <= test->size.pixels : size >= test->size.pixels;
    }
    }
    return false;
}

[[nodiscard]] static bool queries_hold(const css_media *media, double width, double height)
{
    for (int i = 0; i < media->count;)
    {
        bool negated = media->tests[i].negated, holds = true;
        do
            holds = test_holds(&media->tests[i], width, height) && holds;
        while (++i < media->count && !media->tests[i].startsQuery);
        if (holds != negated)
            return true;
    }
    return !media->count;
}

bool css_media_update(css_media *list, double width, double height)
{
    bool changed = false;
    for (css_media *media = list; media; media = media->next)
    {
        bool holds = (!media->outer || media->outer->holds) && queries_hold(media, width, height);
        changed = changed || holds != media->holds;
        media->holds = holds;
    }
    return changed;
}

void css_media_free(css_media *list)
{
    for (css_media *next; list; list = next)
    {
        next = list->next;
        DBJ_FREE(list);
    }
}
