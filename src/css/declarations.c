#include "css/font_face.h"
#include "css/grid.h"
#include "css/style.h"
#include "css/system_fonts.h"
#include "css/values.h"
#include "html/dom_node.h"
#include <dbj_log.h>
#include <dbj_str_view.h>

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* One to four lengths, for the sides of a box. False, setting nothing, if one of
   them cannot be read. */
static bool apply_box_shorthand(const char *value, css_length *top, css_length *right,
                              css_length *bottom, css_length *left)
{
    constexpr int boxShorthandSides = 4;

    css_length values[boxShorthandSides];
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

/* The logical names, for text that runs left to right and top to bottom. */
[[nodiscard]] static const char *physical_name(const char *key)
{
    static const struct { const char *logical, *physical; } names[] = {
        {"margin-inline-start", "margin-left"}, {"margin-inline-end", "margin-right"},
        {"margin-block-start", "margin-top"}, {"margin-block-end", "margin-bottom"},
        {"padding-inline-start", "padding-left"}, {"padding-inline-end", "padding-right"},
        {"padding-block-start", "padding-top"}, {"padding-block-end", "padding-bottom"}};
    for (size_t i = 0; i < sizeof(names) / sizeof(*names); i++)
        if (!strcasecmp(key, names[i].logical))
            return names[i].physical;
    return key;
}

/* key: inherit */
static void apply_inherit(dom_node *tag, const char *key)
{
    if (!tag->parent)
        return;
    css_styles inherited = css_inherited_style(tag);
    const css_styles *parent = &tag->parent->style;
    css_styles *style = &tag->style;

    if (!strcasecmp(key, "color"))
        style->color = inherited.color;
    else if (!strcasecmp(key, "font-size"))
        style->fontsize = inherited.fontsize;
    else if (!strcasecmp(key, "font-weight"))
        style->fontweight = inherited.fontweight;
    else if (!strcasecmp(key, "font-family"))
        style->fontFamily = inherited.fontFamily;
    else if (!strcasecmp(key, "line-height"))
        style->lineheight = inherited.lineheight;
    else if (!strcasecmp(key, "font"))
    {
        style->fontsize = inherited.fontsize;
        style->fontweight = inherited.fontweight;
        style->fontFamily = inherited.fontFamily;
        style->lineheight = inherited.lineheight;
    }
    else if (!strcasecmp(key, "text-align"))
        style->textalign = inherited.textalign;
    else if (!strcasecmp(key, "letter-spacing"))
        style->letterSpacing = inherited.letterSpacing;
    else if (!strcasecmp(key, "text-underline-offset"))
        style->underlineOffset = inherited.underlineOffset;
    else if (!strcasecmp(key, "visibility"))
        style->hidden = inherited.hidden;
    else if (!strcasecmp(key, "background") || !strcasecmp(key, "background-color"))
        style->background = parent->background;
    else if (!strcasecmp(key, "min-width"))
        style->minWidth = parent->minWidth;
    else if (!strcasecmp(key, "min-height"))
        style->minHeight = parent->minHeight;
    else if (!strcasecmp(key, "box-sizing"))
        style->borderBox = parent->borderBox;
    else if (!strcasecmp(key, "align-items"))
        style->alignItems = parent->alignItems;
    else if (!strcasecmp(key, "flex-wrap"))
        style->flexWrap = parent->flexWrap;
    else if (!strcasecmp(key, "display"))
    {
        style->displayInner = parent->displayInner;
        style->displayOuter = parent->displayOuter;
    }
}

static bool read_color(char *value, SDL_Color *out)
{
    int r = -1, g = 0, b = 0, a = 255;
    parse_color(value, 0, (int)strlen(value), &r, &g, &b, &a);
    if (r < 0) // No recognized color was parsed.
        return false;
    *out = (SDL_Color){(Uint8)r, (Uint8)g, (Uint8)b, (Uint8)a};
    return true;
}

/* The shorthand sets every background property, so a value naming no colour, such as
   "none" or "0 0", makes the background transparent. */
static void apply_background(dom_node *tag, const char *value)
{
    tag->style.background = (SDL_Color){};
    while (*value)
    {
        if (isspace((unsigned char)*value))
        {
            value++;
            continue;
        }
        const char *end = css_value_part_end(value);
        char part[cssValueSize];
        size_t length = (size_t)(end - value);
        memcpy(part, value, length); /* value is itself shorter than cssValueSize */
        part[length] = '\0';
        if (read_color(part, &tag->style.background))
            return;
        value = end;
    }
}

static void apply_gap(const char *value, css_length *row, css_length *column)
{
    css_length ignored;
    apply_box_shorthand(value, row, column, &ignored, &ignored);
}

/* tag is a ::before or ::after: its text becomes what "content" says. Without a string
   to show it is left with no text, and css_generate() then drops it. */
static void apply_content(dom_node *tag, const char *value)
{
    dom_node *old = tag->first;
    if (old)
    {
        dom_remove(old);
        dom_free(old);
    }

    char text[cssValueSize];
    if (!css_content_read(value, text) || !text[0])
        return;

    /* malloc and calloc, not DBJ_MALLOC: dom_free() frees nodes with free(). */
    size_t len = strlen(text);
    char *owned = malloc(len);
    dom_node *child = calloc(1, sizeof(*child));
    if (!owned || !child)
    {
        DBJ_FATAL_LOG("Out of memory: apply_content");
        exit(1);
    }
    memcpy(owned, text, len);
    child->kind = DOM_TEXT;
    child->text.owned = owned;
    child->text.content = slice_make(len, owned);
    dom_append(tag, child);
}

typedef struct { const char *name; int value; } css_keyword;

static const css_keyword justifyNames[] = {
    {"center", JUSTIFY_CENTER}, {"flex-end", JUSTIFY_END}, {"end", JUSTIFY_END},
    {"right", JUSTIFY_END}, {"space-between", JUSTIFY_SPACE_BETWEEN},
    {"space-around", JUSTIFY_SPACE_AROUND}, {"space-evenly", JUSTIFY_SPACE_EVENLY}};

static const css_keyword alignNames[] = {
    {"flex-start", ALIGN_START}, {"start", ALIGN_START}, {"self-start", ALIGN_START},
    {"baseline", ALIGN_START}, {"center", ALIGN_CENTER}, {"flex-end", ALIGN_END},
    {"end", ALIGN_END}, {"self-end", ALIGN_END}};

static const css_keyword positionNames[] = {
    {"relative", POSITION_RELATIVE}, {"absolute", POSITION_ABSOLUTE},
    {"fixed", POSITION_FIXED}, {"sticky", POSITION_STICKY}};

/* 0, each property's own default, for a word not in the list. */
[[nodiscard]] static int read_keyword(const char *value, size_t count, const css_keyword names[static count])
{
    for (size_t i = 0; i < count; i++)
        if (!strcasecmp(value, names[i].name))
            return names[i].value;
    return 0;
}

[[nodiscard]] static align_items read_align(const char *value)
{
    return read_keyword(value, sizeof(alignNames) / sizeof(*alignNames), alignNames);
}

/* place-items: <align-items> <justify-items>, or one value for both */
static void apply_place_items(css_styles *style, const char *value)
{
    const char *end = css_value_part_end(value);
    const char *second = end + strspn(end, " \t\r\n");
    char first[cssValueSize];
    size_t len = (size_t)(end - value);
    memcpy(first, value, len); /* value is itself shorter than cssValueSize */
    first[len] = '\0';
    style->alignItems = read_align(first);
    style->justifyItems = *second ? read_align(second) : style->alignItems;
}

/* The @font-face rule of list, if any, whose family is name, already fetched; nullptr
   while that fetch is still pending or failed, so the caller falls through instead. */
/* The best-matching @font-face among every one fetched under this family -- a family with
   several faces (Google Fonts, most of all) lists one @font-face per style/weight
   combination under the same family name, in no particular order; nothing here ever asks
   for italic (no CSS font-style is read on an ordinary element), so a normal-style face
   always wins over an italic/oblique one regardless of weight, and only among faces tied
   on that does the nearest weight to requestedWeight decide. */
[[nodiscard]] static const css_font_face *match_font_face(const css_font_face *list, const char *name, size_t len,
                                                           double requestedWeight)
{
    const css_font_face *best = nullptr;
    for (; list; list = list->next)
    {
        if (!list->bytes || slice_len(list->family) != len || strncasecmp(slice_ptr(list->family), name, len))
            continue;
        if (!best || (best->italic && !list->italic) ||
            (best->italic == list->italic && fabs(list->weight - requestedWeight) < fabs(best->weight - requestedWeight)))
            best = list;
    }
    return best;
}

/* The list's own @font-face match if one of its names was fetched, else the list's first
   choice matched against this machine's installed fonts (see
   architecture/feasible/application/fonts_solution/fonts_solution.md), falling back to
   this machine's own default sans-serif if fontconfig has no match either. */
[[nodiscard]] static css_font_family read_font_family(const char *value, css_font_cache *fontCache, double requestedWeight)
{
    static const char around[] = " \t\r\n\"'";

    const char *firstName = nullptr;
    size_t firstLen = 0;

    while (*value)
    {
        const char *name = value + strspn(value, around);
        const char *end = name + strcspn(name, ",");
        value = *end ? end + 1 : end;
        while (end > name && strchr(around, end[-1]))
            end--;
        size_t len = (size_t)(end - name);
        if (!firstName && len)
        {
            firstName = name;
            firstLen = len;
        }
        const css_font_face *face = fontCache ? match_font_face(fontCache->fontFaces, name, len, requestedWeight) : nullptr;
        if (face)
            return (css_font_family){.tag = FONT_FACE, .face = face};
    }

    const char *systemPath = firstName && fontCache ? system_font_match(fontCache, firstName, firstLen) : nullptr;
    return systemPath ? (css_font_family){.tag = FONT_SYSTEM, .systemFontPath = systemPath}
                       : (css_font_family){.tag = FONT_DEFAULT};
}

/* False for a word that is no weight. */
[[nodiscard]] static bool read_font_weight(const dom_node *tag, const char *value, double *weight)
{
    double inherited = css_inherited_style(tag).fontweight.value;
    char *end;

    if (!strcasecmp(value, "bold"))
        *weight = 700;
    else if (!strcasecmp(value, "normal"))
        *weight = 400;
    else if (!strcasecmp(value, "bolder"))
        *weight = inherited < 350 ? 400 : inherited < 550 ? 700 : 900;
    else if (!strcasecmp(value, "lighter"))
        *weight = inherited < 550 ? 100 : inherited < 750 ? 400 : 700;
    else
    {
        *weight = strtod(value, &end);
        return end != value && !*end;
    }
    return true;
}

/* flex: <grow> <shrink> <basis>. Left out, they are not the initial values: "flex: 1"
   shares out all the space, whatever the content. */
static void apply_flex(css_styles *style, const char *value)
{
    style->flexGrow = style->flexShrink = 1;
    style->flexBasis = make_css_length(0, CSS_AUTO);
    if (!strcasecmp(value, "auto"))
        return;
    if (!strcasecmp(value, "none") || !strcasecmp(value, "initial"))
    {
        style->flexGrow = 0;
        style->flexShrink = strcasecmp(value, "none") ? 1 : 0;
        return;
    }

    style->flexBasis = make_css_length(0, CSS_PERCENT);
    int numbers = 0;
    while (*(value += strspn(value, " \t\r\n")))
    {
        const char *partEnd = css_value_part_end(value);
        char *end;
        double number = strtod(value, &end);
        if (end == partEnd && end != value && numbers < 2)
            *(numbers++ ? &style->flexShrink : &style->flexGrow) = number;
        else
        {
            char part[cssValueSize];
            size_t len = (size_t)(partEnd - value);
            memcpy(part, value, len); /* value is itself shorter than cssValueSize */
            part[len] = '\0';
            css_length basis;
            if (css_length_read(part, &basis))
                style->flexBasis = basis;
        }
        value = partEnd;
    }
}

/* One part of a border: its width, its style or its colour, whichever it reads as. */
static void apply_border_part(css_border *border, char *part)
{
    static const dbj_str_view styles[] = {
        DBJ_SS_INIT("solid"),  DBJ_SS_INIT("dashed"), DBJ_SS_INIT("dotted"), DBJ_SS_INIT("double"),
        DBJ_SS_INIT("groove"), DBJ_SS_INIT("ridge"),  DBJ_SS_INIT("inset"),  DBJ_SS_INIT("outset")};
    css_length width;

    if (!strcasecmp(part, "none") || !strcasecmp(part, "hidden"))
        border->shown = false;
    else if (!strcasecmp(part, "thin"))
        border->width = make_css_length(1, CSS_PX);
    else if (!strcasecmp(part, "medium"))
        border->width = make_css_length(3, CSS_PX);
    else if (!strcasecmp(part, "thick"))
        border->width = make_css_length(5, CSS_PX);
    else if (!strcasecmp(part, "currentcolor"))
        border->colored = false;
    else if (css_length_read(part, &width) && !css_length_is_auto(width))
        border->width = width;
    else if (read_color(part, &border->color))
        border->colored = true;
    else
        for (size_t i = 0; i < sizeof(styles) / sizeof(*styles); i++)
            if (!strcasecmp(part, styles[i].data))
                border->shown = true;
}

/* border, border-<side>, and either of them with -width, -style or -color added.
   False when key is none of these. */
[[nodiscard]] static bool apply_border(dom_node *tag, const char *key, const char *value)
{
    static const struct { const char *name; bool on[boxSides]; } groups[] = {
        {"-top", {[SIDE_TOP] = true}}, {"-right", {[SIDE_RIGHT] = true}},
        {"-bottom", {[SIDE_BOTTOM] = true}}, {"-left", {[SIDE_LEFT] = true}},
        {"-inline-start", {[SIDE_LEFT] = true}}, {"-inline-end", {[SIDE_RIGHT] = true}},
        {"-block-start", {[SIDE_TOP] = true}}, {"-block-end", {[SIDE_BOTTOM] = true}},
        {"-inline", {[SIDE_LEFT] = true, [SIDE_RIGHT] = true}},
        {"-block", {[SIDE_TOP] = true, [SIDE_BOTTOM] = true}},
        {"", {true, true, true, true}}}; /* last: every key starts with it */
    constexpr size_t wordLength = sizeof("border") - 1;

    if (strncasecmp(key, "border", wordLength))
        return false;
    key += wordLength;
    size_t group = 0;
    while (strncasecmp(key, groups[group].name, strlen(groups[group].name)))
        group++;
    key += strlen(groups[group].name);
    bool whole = !*key;
    if (!whole && strcasecmp(key, "-width") && strcasecmp(key, "-style") && strcasecmp(key, "-color"))
        return false;

    /* Of one to four widths, styles or colours, which one is for which side. */
    static const int partOf[boxSides][boxSides] = {{0, 0, 0, 0}, {0, 1, 0, 1}, {0, 1, 2, 1}, {0, 1, 2, 3}};
    char parts[boxSides][cssValueSize];
    int count = 0;
    while (*(value += strspn(value, " \t\r\n")) && count < boxSides)
    {
        const char *end = css_value_part_end(value);
        size_t len = (size_t)(end - value);
        memcpy(parts[count], value, len); /* value is itself shorter than cssValueSize */
        parts[count++][len] = '\0';
        value = end;
    }

    for (int side = 0; side < boxSides && count; side++)
    {
        css_border *border = &tag->style.border[side];
        if (!groups[group].on[side])
            continue;
        if (!whole)
        {
            apply_border_part(border, parts[partOf[count - 1][side]]);
            continue;
        }
        *border = (css_border){.width = make_css_length(3, CSS_PX)};
        for (int i = 0; i < count; i++)
            apply_border_part(border, parts[i]);
    }
    return true;
}

/* transform: only the functions that move a box are applied; any other is skipped. */
static void apply_transform(css_styles *style, const char *value)
{
    style->translateX = style->translateY = make_css_length(0, CSS_PX);
    while (*(value += strspn(value, " \t\r\n")))
    {
        const char *end = css_value_part_end(value);
        size_t nameLength = strcspn(value, "(");
        const char *at = value + nameLength + 1;
        bool both = (nameLength == 9 && !strncasecmp(value, "translate", 9)) ||
                    (nameLength == 11 && !strncasecmp(value, "translate3d", 11));
        bool onlyX = nameLength == 10 && !strncasecmp(value, "translateX", 10);
        bool onlyY = nameLength == 10 && !strncasecmp(value, "translateY", 10);
        value = end;

        for (int axis = onlyY; at < end && (both || onlyX || onlyY) && axis < (both ? 2 : onlyY + 1); axis++)
        {
            char part[cssValueSize]; /* longer than value, which is shorter than cssValueSize */
            size_t len = 0;
            at += strspn(at, " \t\r\n");
            for (int depth = 0; at < end && (depth || (*at != ',' && *at != ')')); at++)
            {
                depth += (*at == '(') - (*at == ')');
                part[len++] = *at;
            }
            at++;
            while (len && isspace((unsigned char)part[len - 1]))
                len--;
            part[len] = '\0';

            css_length length;
            if (css_length_read(part, &length) && !css_length_is_auto(length))
                *(axis ? &style->translateY : &style->translateX) = length;
        }
    }
}

static void apply_declaration(dom_node *tag, const char *key, char *value, css_font_cache *fontCache)
{
    key = physical_name(key);
    if (!strcasecmp(value, "inherit"))
    {
        apply_inherit(tag, key);
        return;
    }

    if (apply_border(tag, key, value) || css_grid_apply(tag, key, value))
        return;
    if (!strcasecmp(key, "transform"))
    {
        apply_transform(&tag->style, value);
        return;
    }

    css_length length;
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
    else if (!strcasecmp(key, "min-width"))
        tag->style.minWidth = length;
    else if (!strcasecmp(key, "min-height"))
        tag->style.minHeight = length;
    else if (!strcasecmp(key, "box-sizing"))
        tag->style.borderBox = !strcasecmp(value, "border-box");
    else if (!strcasecmp(key, "margin"))
        apply_box_shorthand(value, &tag->style.margintop, &tag->style.marginright,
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
        apply_box_shorthand(value, &tag->style.paddingtop, &tag->style.paddingright,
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
    {
        char *end;
        double number = strtod(value, &end);
        tag->style.lineheight = end != value && !*end ? make_css_length(number, CSS_NUMBER) : length;
    }
    else if (!strcasecmp(key, "letter-spacing"))
        tag->style.letterSpacing = css_length_is_auto(length) ? make_css_length(0, CSS_PX) : length;
    else if (!strcasecmp(key, "font-weight"))
    {
        double weight;
        if (read_font_weight(tag, value, &weight))
            tag->style.fontweight = make_css_length(weight, CSS_PX);
    }
    else if (!strcasecmp(key, "font-family"))
        /* Same "good enough, not exact cascade order" reading of the tag's own weight so
           far that read_font_weight() above already relies on for bolder/lighter. */
        tag->style.fontFamily = read_font_family(value, fontCache, css_inherited_style(tag).fontweight.value);
    else if (!strcasecmp(key, "text-align"))
    {
        double alignment = !strcasecmp(value, "center") ? 1 :
                           !strcasecmp(value, "right") ? 2 : 0;
        tag->style.textalign = make_css_length(alignment, CSS_PX);
    }
    else if (!strcasecmp(key, "border-radius"))
        tag->style.borderRadius = length;
    else if (!strcasecmp(key, "list-style") || !strcasecmp(key, "list-style-type"))
    {
        if (slice_has_word(slice_make(strlen(value), value), "none"))
            tag->style.marker = false;
    }
    else if (!strcasecmp(key, "display"))
    {
        if (strcasecmp(value, "list-item"))
            tag->style.marker = false;
        if (!strcasecmp(value, "flex") || !strcasecmp(value, "inline-flex"))
        {
            tag->style.displayInner = DISPLAY_INNER_FLEX;
            tag->style.displayOuter = !strcasecmp(value, "flex") ? DISPLAY_OUTER_BLOCK : DISPLAY_OUTER_INLINE;
        }
        else if (!strcasecmp(value, "grid") || !strcasecmp(value, "inline-grid"))
        {
            tag->style.displayInner = DISPLAY_INNER_GRID;
            tag->style.displayOuter = !strcasecmp(value, "grid") ? DISPLAY_OUTER_BLOCK : DISPLAY_OUTER_INLINE;
        }
        else if (!strcasecmp(value, "inline-block"))
        {
            tag->style.displayInner = DISPLAY_INNER_FLOW_ROOT;
            tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        }
        else if (!strcasecmp(value, "block") || !strcasecmp(value, "list-item"))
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
        apply_gap(value, &tag->style.rowGap, &tag->style.columnGap);
    else if (!strcasecmp(key, "row-gap"))
        tag->style.rowGap = length;
    else if (!strcasecmp(key, "column-gap"))
        tag->style.columnGap = length;
    else if (!strcasecmp(key, "justify-content"))
        tag->style.justifyContent = read_keyword(value, sizeof(justifyNames) / sizeof(*justifyNames), justifyNames);
    else if (!strcasecmp(key, "position"))
        tag->style.position = read_keyword(value, sizeof(positionNames) / sizeof(*positionNames), positionNames);
    /* scroll and auto both clip visually too -- this renderer has no internal scrolling
       to offer inside the box, only the page as a whole, so there is nothing else either
       could mean here. visible is the default (reset by css_inherited_style() on every
       restyle, since overflow does not inherit), so no explicit case is needed for it. */
    else if (!strcasecmp(key, "overflow") || !strcasecmp(key, "overflow-x") || !strcasecmp(key, "overflow-y"))
        tag->style.clipsOverflow = strcasecmp(value, "visible") != 0;
    else if (!strcasecmp(key, "visibility"))
        tag->style.hidden = !strcasecmp(value, "hidden") || !strcasecmp(value, "collapse");
    else if (!strcasecmp(key, "opacity"))
    {
        char *end;
        double opacity = strtod(value, &end);
        if (end == value)
            return;
        if (*end == '%')
            opacity /= 100;
        tag->style.opacity = opacity < 0 ? 0 : opacity > 1 ? 1 : opacity;
    }
    else if (!strcasecmp(key, "text-decoration") || !strcasecmp(key, "text-decoration-line"))
        tag->style.underline = slice_has_word(slice_make(strlen(value), value), "underline");
    else if (!strcasecmp(key, "text-underline-offset"))
        tag->style.underlineOffset = length;
    else if (!strcasecmp(key, "content"))
    {
        if (tag->element.generated)
            apply_content(tag, value);
    }
    else if (!strcasecmp(key, "flex-direction"))
        tag->style.flexDirection = !strcasecmp(value, "column");
    else if (!strcasecmp(key, "flex-wrap"))
        tag->style.flexWrap = !strcasecmp(value, "wrap");
    else if (!strcasecmp(key, "align-items"))
        tag->style.alignItems = read_align(value);
    else if (!strcasecmp(key, "justify-items"))
        tag->style.justifyItems = read_align(value);
    else if (!strcasecmp(key, "place-items"))
        apply_place_items(&tag->style, value);
    else if (!strcasecmp(key, "align-self"))
        tag->style.alignSelf = !strcasecmp(value, "auto") ? ALIGN_AUTO : read_align(value);
    else if (!strcasecmp(key, "justify-self"))
        tag->style.justifySelf = !strcasecmp(value, "auto") ? ALIGN_AUTO : read_align(value);
    else if (!strcasecmp(key, "flex"))
        apply_flex(&tag->style, value);
    else if (!strcasecmp(key, "flex-grow"))
        tag->style.flexGrow = strtod(value, nullptr);
    else if (!strcasecmp(key, "flex-shrink"))
        tag->style.flexShrink = strtod(value, nullptr);
    else if (!strcasecmp(key, "flex-basis"))
        tag->style.flexBasis = length;
    else if (!strcasecmp(key, "color"))
        read_color(value, &tag->style.color);
    else if (!strcasecmp(key, "background-color"))
        read_color(value, &tag->style.background);
    else if (!strcasecmp(key, "background"))
        apply_background(tag, value);
}

/* If the value at content[start..end) ends in "!important", returns where the
   value itself ends; otherwise -1. */
[[nodiscard]] static int important_value_end(const char *content, int start, int end)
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

void parse_css_properties(dom_node *tag, const char *content, int ind, int len, css_pass pass,
                        css_font_cache *fontCache)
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
        int importantEnd = important_value_end(content, valueStart, valueEnd);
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
                DBJ_FATAL_LOG("Out of memory: parse_css_properties: css_custom_property_set failed");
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
            apply_declaration(tag, key, value, fontCache);

        if (ind < end && content[ind] == ';')
            ind++;
    }
}
