#include "css/values.h"

#include <dbj_alloc.h>

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ---------- custom properties and var() ---------- */

/* Names are case-sensitive: --Gap is not --gap. */
[[nodiscard]] static css_custom_property *find_own(const dom_node *tag, dbj_str_slice name)
{
    for (css_custom_property *prop = tag->element.customProperties; prop; prop = prop->next)
        if (slice_len(prop->name) == slice_len(name) &&
            memcmp(slice_ptr(prop->name), slice_ptr(name), slice_len(name)) == 0)
            return prop;
    return nullptr;
}

bool css_custom_property_set(dom_node *tag, dbj_str_slice name, dbj_str_slice value)
{
    css_custom_property *prop = find_own(tag, name);
    if (!prop)
    {
        prop = DBJ_MALLOC(sizeof(*prop));
        if (!prop)
            return false;
        prop->name = name;
        prop->next = tag->element.customProperties;
        tag->element.customProperties = prop;
    }
    prop->value = value;
    return true;
}

void css_custom_properties_free(css_custom_property *list)
{
    while (list)
    {
        css_custom_property *next = list->next;
        DBJ_FREE(list);
        list = next;
    }
}

typedef struct expansion
{
    char *out;
    size_t len;
    int varsLeft; /* a short stylesheet can nest var()s into millions of them */
} expansion;

[[nodiscard]] static bool emit(expansion *to, size_t len, const char text[static len])
{
    if (len >= cssValueSize - to->len)
        return false;
    memcpy(to->out + to->len, text, len);
    to->len += len;
    return true;
}

[[nodiscard]] static dbj_str_slice trimmed(const char *start, const char *end)
{
    while (start < end && isspace((unsigned char)*start))
        start++;
    while (end > start && isspace((unsigned char)end[-1]))
        end--;
    return slice_make((size_t)(end - start), start);
}

/* cur is at a quote: just past the matching one, or past cur if there is none. */
[[nodiscard]] static const char *skip_quoted(const char *cur, const char *end)
{
    for (const char *ptr = cur + 1; ptr < end; ptr++)
    {
        if (*ptr == '\\')
            ptr++;
        else if (*ptr == *cur)
            return ptr + 1;
    }
    return cur + 1;
}

/* cur is just after a '(': its matching ')', or nullptr. */
[[nodiscard]] static const char *closing_paren(const char *cur, const char *end)
{
    int depth = 0;
    while (cur < end)
    {
        if (*cur == '"' || *cur == '\'')
        {
            cur = skip_quoted(cur, end);
            continue;
        }
        if (*cur == '(')
            depth++;
        else if (*cur == ')' && depth-- == 0)
            return cur;
        cur++;
    }
    return nullptr;
}

[[nodiscard]] static bool is_name_char(char value)
{
    return isalnum((unsigned char)value) || value == '-' || value == '_' || (unsigned char)value >= 0x80;
}

[[nodiscard]] static bool expand_into(expansion *to, const dom_node *tag, dbj_str_slice value, int depth);

/* inside is what is between the brackets of var(). */
[[nodiscard]] static bool expand_var(expansion *to, const dom_node *tag, dbj_str_slice inside, int depth)
{
    constexpr int maxDepth = 16; /* also what stops --a: var(--a) */
    if (depth >= maxDepth || to->varsLeft-- <= 0)
        return false;

    const char *start = slice_ptr(inside), *end = start + slice_len(inside);
    const char *comma = memchr(start, ',', slice_len(inside));
    dbj_str_slice name = trimmed(start, comma ? comma : end);

    size_t before = to->len;
    for (const dom_node *node = tag; node; node = node->parent)
    {
        const css_custom_property *prop = find_own(node, name);
        if (!prop)
            continue;
        /* A var() inside it is looked up from the element it was set on. */
        if (expand_into(to, node, prop->value, depth + 1))
            return true;
        to->len = before;
        break;
    }
    return comma && expand_into(to, tag, trimmed(comma + 1, end), depth + 1);
}

[[nodiscard]] static bool expand_into(expansion *to, const dom_node *tag, dbj_str_slice value, int depth)
{
    const char *start = slice_ptr(value), *end = start + slice_len(value);
    const char *cur = start;
    while (cur < end)
    {
        if (*cur == '"' || *cur == '\'')
        {
            const char *next = skip_quoted(cur, end);
            if (!emit(to, (size_t)(next - cur), cur))
                return false;
            cur = next;
            continue;
        }
        bool isVar = end - cur > 4 && !strncasecmp(cur, "var(", 4) &&
                     (cur == start || !is_name_char(cur[-1]));
        if (!isVar)
        {
            if (!emit(to, 1, cur))
                return false;
            cur++;
            continue;
        }

        const char *inside = cur + 4;
        const char *close = closing_paren(inside, end);
        /* The spaces keep "var(--gap)0" two values, not one longer number. */
        if (!close || !emit(to, 1, " ") ||
            !expand_var(to, tag, slice_make((size_t)(close - inside), inside), depth) ||
            !emit(to, 1, " "))
            return false;
        cur = close + 1;
    }
    return true;
}

bool css_value_expand(const dom_node *tag, dbj_str_slice value, char out[static cssValueSize])
{
    expansion to = {.out = out, .varsLeft = 256};
    if (!expand_into(&to, tag, value, 0))
        return false;

    dbj_str_slice text = trimmed(out, out + to.len);
    memmove(out, slice_ptr(text), slice_len(text));
    out[slice_len(text)] = '\0';
    return true;
}

const char *css_value_part_end(const char *value)
{
    const char *end = value + strlen(value);
    for (const char *cur = value; cur < end; cur++)
    {
        if (isspace((unsigned char)*cur))
            return cur;
        if (*cur == '(')
        {
            const char *close = closing_paren(cur + 1, end);
            return close ? close + 1 : end;
        }
    }
    return end;
}

/* cur is just after a backslash in a string: writes the character it stands for,
   and returns where the string goes on. */
[[nodiscard]] static const char *read_escape(const char *cur, char out[static 4], size_t *len)
{
    uint32_t code = 0;
    int digits = 0;
    for (; digits < 6 && isxdigit((unsigned char)*cur); digits++, cur++)
    {
        int digit = tolower((unsigned char)*cur);
        code = code * 16 + (uint32_t)(isdigit(digit) ? digit - '0' : digit - 'a' + 10);
    }
    if (digits == 0) /* an ordinary character, such as a quote */
    {
        out[0] = *cur;
        *len = 1;
        return cur + 1;
    }
    bool valid = code && code <= 0x10FFFF && (code < 0xD800 || code > 0xDFFF);
    *len = dom_put_utf8(out, valid ? code : 0xFFFD);
    return *cur == ' ' ? cur + 1 : cur; /* one space may end the digits */
}

bool css_content_read(const char *value, char out[static cssValueSize])
{
    size_t len = 0;
    const char *cur = value;
    while (*cur)
    {
        if (isspace((unsigned char)*cur))
        {
            cur++;
            continue;
        }
        char quote = *cur++;
        if (quote != '"' && quote != '\'')
            return false;
        while (*cur && *cur != quote)
        {
            char bytes[4] = {*cur};
            size_t count = 1;
            if (*cur == '\\' && cur[1])
                cur = read_escape(cur + 1, bytes, &count);
            else
                cur++;
            if (len + count >= cssValueSize)
                return false;
            memcpy(out + len, bytes, count);
            len += count;
        }
        if (!*cur)
            return false;
        cur++;
    }
    out[len] = '\0';
    return true;
}

/* ---------- lengths and calc() ---------- */

/* Reads a unit and moves past it. False, not moving, if there is none it knows. */
static bool read_unit(const char **cur, css_unit *unit)
{
    static const struct { const char *name; css_unit unit; } units[] = {
        {"px", CSS_PX}, {"vw", CSS_VW}, {"vh", CSS_VH}, {"rem", CSS_REM},
        {"em", CSS_EM}, {"pt", CSS_PT}, {"%", CSS_PERCENT}};
    for (size_t i = 0; i < sizeof(units) / sizeof(*units); i++)
    {
        size_t len = strlen(units[i].name);
        if (!strncasecmp(*cur, units[i].name, len))
        {
            *cur += len;
            *unit = units[i].unit;
            return true;
        }
    }
    return false;
}

static void skip_space(const char **cur)
{
    while (isspace((unsigned char)**cur))
        (*cur)++;
}

/* A number, such as the 2 in calc(1px * 2), or a sum of lengths. */
typedef struct calc_term
{
    bool isNumber;
    union
    {
        double number;
        css_calc sum;
    };
} calc_term;

[[nodiscard]] static bool read_sum(const char **cur, calc_term *out);

[[nodiscard]] static css_calc scaled(css_calc sum, double by)
{
    return (css_calc){
        .px = (float)(sum.px * by), .percent = (float)(sum.percent * by),
        .vw = (float)(sum.vw * by), .vh = (float)(sum.vh * by),
        .em = (float)(sum.em * by), .rem = (float)(sum.rem * by)};
}

[[nodiscard]] static css_calc added(css_calc one, css_calc two)
{
    return (css_calc){
        .px = one.px + two.px, .percent = one.percent + two.percent,
        .vw = one.vw + two.vw, .vh = one.vh + two.vh,
        .em = one.em + two.em, .rem = one.rem + two.rem};
}

[[nodiscard]] static css_calc sum_of(double value, css_unit unit)
{
    float amount = (float)value;
    switch (unit)
    {
    case CSS_PX:
        return (css_calc){.px = amount};
    case CSS_PERCENT:
        return (css_calc){.percent = amount};
    case CSS_VW:
        return (css_calc){.vw = amount};
    case CSS_VH:
        return (css_calc){.vh = amount};
    case CSS_EM:
        return (css_calc){.em = amount};
    case CSS_REM:
        return (css_calc){.rem = amount};
    case CSS_PT:
        return (css_calc){.px = (float)(value * 96.0 / 72.0)};
    case CSS_AUTO:
    case CSS_FIT_CONTENT:
    case CSS_MIN_CONTENT:
    case CSS_MAX_CONTENT:
    case CSS_NUMBER:
    case CSS_CALC:
        break; /* read_unit() never gives these */
    }
    return (css_calc){};
}

/* A bracketed sum, a nested calc(), or a number with or without a unit. */
[[nodiscard]] static bool read_factor(const char **cur, calc_term *out)
{
    skip_space(cur);
    if (!strncasecmp(*cur, "calc(", 5))
        *cur += 4;
    if (**cur == '(')
    {
        (*cur)++;
        if (!read_sum(cur, out))
            return false;
        skip_space(cur);
        if (**cur != ')')
            return false;
        (*cur)++;
        return true;
    }

    /* strtod() also takes "inf", "nan" and hexadecimal; CSS does not. */
    const char *digits = *cur + (**cur == '+' || **cur == '-');
    if ((!isdigit((unsigned char)digits[0]) && digits[0] != '.') || tolower((unsigned char)digits[1]) == 'x')
        return false;
    char *end;
    double value = strtod(*cur, &end);
    if (end == *cur)
        return false;
    *cur = end;

    css_unit unit;
    if (read_unit(cur, &unit))
        *out = (calc_term){.isNumber = false, .sum = sum_of(value, unit)};
    else
        *out = (calc_term){.isNumber = true, .number = value};
    return !is_name_char(**cur); /* an unknown unit */
}

[[nodiscard]] static bool read_product(const char **cur, calc_term *out)
{
    if (!read_factor(cur, out))
        return false;
    for (;;)
    {
        skip_space(cur);
        char sign = **cur;
        if (sign != '*' && sign != '/')
            return true;
        (*cur)++;

        calc_term right;
        if (!read_factor(cur, &right))
            return false;
        if (sign == '/')
        {
            if (!right.isNumber || right.number == 0)
                return false;
            right.number = 1 / right.number;
        }

        if (out->isNumber && right.isNumber)
            out->number *= right.number;
        else if (right.isNumber)
            out->sum = scaled(out->sum, right.number);
        else if (out->isNumber)
            *out = (calc_term){.isNumber = false, .sum = scaled(right.sum, out->number)};
        else
            return false; /* a length times a length */
    }
}

[[nodiscard]] static bool read_sum(const char **cur, calc_term *out)
{
    if (!read_product(cur, out))
        return false;
    for (;;)
    {
        skip_space(cur);
        char sign = **cur;
        if (sign != '+' && sign != '-')
            return true;
        /* CSS wants a space on both sides: "1px -2px" is not a subtraction. */
        if (!isspace((unsigned char)(*cur)[-1]) || !isspace((unsigned char)(*cur)[1]))
            return false;
        (*cur)++;

        calc_term right;
        if (!read_product(cur, &right) || right.isNumber != out->isNumber)
            return false;
        double by = sign == '-' ? -1 : 1;
        if (out->isNumber)
            out->number += by * right.number;
        else
            out->sum = added(out->sum, scaled(right.sum, by));
    }
}

bool css_length_read(const char *value, css_length *out)
{
    skip_space(&value);

    static const struct { const char *name; css_unit unit; } keywords[] = {
        {"auto", CSS_AUTO}, {"fit-content", CSS_FIT_CONTENT},
        {"min-content", CSS_MIN_CONTENT}, {"max-content", CSS_MAX_CONTENT}};
    for (size_t i = 0; i < sizeof(keywords) / sizeof(*keywords); i++)
    {
        if (!strcasecmp(value, keywords[i].name))
        {
            *out = make_css_length(0, keywords[i].unit);
            return true;
        }
    }

    if (!strncasecmp(value, "min(", 4) || !strncasecmp(value, "max(", 4) || !strncasecmp(value, "clamp(", 6))
        return false;
    if (!strncasecmp(value, "calc(", 5))
    {
        calc_term term;
        if (!read_factor(&value, &term))
            return false;
        *out = term.isNumber ? make_css_length(term.number, CSS_PX)
                             : (css_length){.unit = CSS_CALC, .calc = term.sum};
        return true;
    }

    char *end;
    double amount = strtod(value, &end);
    if (end == value)
    {
        *out = make_css_length(0, CSS_AUTO);
        return true;
    }
    const char *cur = end;
    css_unit unit = CSS_PX;
    read_unit(&cur, &unit);
    *out = make_css_length(amount, unit);
    return true;
}
