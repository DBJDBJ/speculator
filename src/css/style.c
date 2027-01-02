#include "css/grid.h"
#include "css/style.h"
#include "css/values.h"
#include "html/dom_node.h"
#include "renderer/renderer.h"
#include <dbj_log.h>

#include <stdlib.h>

[[nodiscard]] static double computed_font_size(const dom_node *tag)
{
    if (!tag)
        return 16;

    double parentFontSize = computed_font_size(tag->parent);
    css_length size = tag->style.fontsize;
    if (css_length_is_auto(size))
        return parentFontSize;

    return css_length_to_pixels(size, parentFontSize, WINDOW_W, WINDOW_H,
                             parentFontSize, 16);
}

/* A plain number is inherited as it is, for the child to apply to its own font size;
   anything else as the pixels it came to here. */
[[nodiscard]] static css_length computed_line_height(const dom_node *tag)
{
    css_length lineHeight = tag->style.lineheight;
    if (css_length_is_auto(lineHeight) || lineHeight.unit == CSS_NUMBER)
        return lineHeight;

    double fontSize = computed_font_size(tag);
    return make_css_length(css_length_to_pixels(lineHeight, fontSize, WINDOW_W,
                                           WINDOW_H, fontSize, 16), CSS_PX);
}

/* In pixels, so that an em stays one of tag when a child inherits it. */
[[nodiscard]] static css_length computed_length(const dom_node *tag, css_length length)
{
    if (css_length_is_auto(length))
        return length;

    double fontSize = computed_font_size(tag);
    return make_css_length(css_length_to_pixels(length, fontSize, WINDOW_W,
                                           WINDOW_H, fontSize, 16), CSS_PX);
}

css_styles css_inherited_style(const dom_node *tag)
{
    const dom_node *parent = tag->parent;
    if (!parent)
        return (css_styles){
            .color = {0, 0, 0, 255},
            .fontsize = make_css_length(16, CSS_PX),
            .lineheight = make_css_length(0, CSS_AUTO),
            .letterSpacing = make_css_length(0, CSS_PX),
            .underlineOffset = make_css_length(0, CSS_AUTO),
            .textalign = make_css_length(0, CSS_PX)};
    return (css_styles){
        .color = parent->style.color,
        .fontsize = make_css_length(computed_font_size(parent), CSS_PX),
        .fontweight = parent->style.fontweight,
        .fontFamily = parent->style.fontFamily,
        .lineheight = computed_line_height(parent),
        .letterSpacing = computed_length(parent, parent->style.letterSpacing),
        .underlineOffset = computed_length(parent, parent->style.underlineOffset),
        .textalign = parent->style.textalign,
        .hidden = parent->style.hidden};
}

/* Firefox's margin above and below a block, in its own font size. */
static void set_block_margin(dom_node *tag, double em)
{
    tag->style.margintop = make_css_length(em, CSS_EM);
    tag->style.marginbottom = make_css_length(em, CSS_EM);
}

static void set_heading(dom_node *tag, double fontEm, double marginEm)
{
    tag->style.fontsize = make_css_length(fontEm, CSS_EM);
    tag->style.fontweight = make_css_length(700, CSS_PX);
    set_block_margin(tag, marginEm);
}

/* A width or height attribute counts as a style that any rule overrides. */
[[nodiscard]] static css_length size_attr(const dom_node *tag, const char *name)
{
    const dom_attr *attr = dom_attr_find(tag->element.attrs, name);
    char text[16] = {0};
    css_length length;
    if (!attr || slice_len(attr->value) >= sizeof(text))
        return make_css_length(0, CSS_AUTO);
    memcpy(text, slice_ptr(attr->value), slice_len(attr->value));
    return css_length_read(text, &length) ? length : make_css_length(0, CSS_AUTO);
}

/* A frame for something that is not going to be drawn. */
static void set_placeholder(dom_node *tag)
{
    tag->style.framed = true;
    tag->style.background = (SDL_Color){240, 240, 240, 255};
}

static void set_border(dom_node *tag, box_side side, double width, SDL_Color color)
{
    tag->style.border[side] = (css_border){make_css_length(width, CSS_PX), color, true, true};
}

[[nodiscard]] static bool is_inside_list(const dom_node *tag)
{
    for (const dom_node *node = tag->parent; node; node = node->parent)
        if (node->element.html.enum_ == HTML_ELEMENT_UL || node->element.html.enum_ == HTML_ELEMENT_OL)
            return true;
    return false;
}

void parse_style(dom_node *tag, css_font_cache *fontCache)
{
    tag->style = css_inherited_style(tag);
    tag->style.opacity = 1;
    tag->style.width = make_css_length(0, CSS_AUTO);
    for (int side = 0; side < boxSides; side++)
        tag->style.border[side].width = make_css_length(3, CSS_PX); /* once it is shown */

    tag->style.displayInner = DISPLAY_INNER_FLOW;
    tag->style.displayOuter = DISPLAY_OUTER_BLOCK;
    tag->style.rowGap = make_css_length(0, CSS_PX);
    tag->style.columnGap = make_css_length(0, CSS_PX);
    tag->style.flexDirection = 0;
    tag->style.flexWrap = 0;
    tag->style.flexShrink = 1;
    tag->style.alignSelf = ALIGN_AUTO;
    tag->style.justifySelf = ALIGN_AUTO;
    tag->style.gridFlow = GRID_ROWS;
    tag->style.marginleft = make_css_length(0, CSS_PX);
    tag->style.marginright = make_css_length(0, CSS_PX);
    tag->style.margintop = make_css_length(0, CSS_PX);
    tag->style.marginbottom = make_css_length(0, CSS_PX);
    tag->style.fitContent = 0;

    tag->style.paddingleft = make_css_length(0, CSS_PX);
    tag->style.paddingright = make_css_length(0, CSS_PX);
    tag->style.paddingtop = make_css_length(0, CSS_PX);
    tag->style.paddingbottom = make_css_length(0, CSS_PX);

    /* Everything below reads tag->element.*: a DOM_TEXT node's union arm is .text, not
       .element, so touching it here would be the "element.name of a text node is
       garbage" hazard dom_node.h's own comment warns about. A text node always had
       HTML_ELEMENT_UNKNOWN in the old TagNode-based code too (an element-only field,
       zero-initialized for a text node), and UNKNOWN is this switch's own no-op case --
       so skipping the block outright for DOM_TEXT is the same outcome, just reached
       safely instead of by accident. */
    if (tag->kind != DOM_ELEMENT)
        return;

    css_grid_tracks_free(tag->element.gridTracks);
    tag->element.gridTracks = nullptr;

    if (tag->element.generated)
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;

    // Roadmap step 3 of architecture/feasible/application/html_element/html_element.md: switches
    // on tag->element.html.enum_ (built once per dom_node, by dom_parse())
    // instead of repeating a tag->name strcasecmp
    // chain. No default case: -Wswitch-enum makes a kind nothing here
    // handles yet a build break. A kind with no special styling --
    // UNKNOWN (any tag html_element_from_name doesn't recognize), and
    // html/li/title/br/!doctype, none of which this chain
    // special-cased before either -- just breaks, leaving the default
    // style set above untouched.
    switch (tag->element.html.enum_)
    {
    case HTML_ELEMENT_UNKNOWN:
        break;
    /* Void elements with no styling of their own, same default block/flow as UNKNOWN;
       given their own html_element_enum value only so html_element_is_void() can
       switch on them. */
    case HTML_ELEMENT_META:
    case HTML_ELEMENT_AREA:
    case HTML_ELEMENT_BASE:
    case HTML_ELEMENT_COL:
    case HTML_ELEMENT_EMBED:
    case HTML_ELEMENT_SOURCE:
    case HTML_ELEMENT_TRACK:
    case HTML_ELEMENT_WBR:
    case HTML_ELEMENT_PARAM:
        break;
    case HTML_ELEMENT_HEAD:
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        tag->style.displayOuter = DISPLAY_OUTER_NONE;
        break;
    case HTML_ELEMENT_STYLE:
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        tag->style.displayOuter = DISPLAY_OUTER_NONE;
        break;
    case HTML_ELEMENT_SCRIPT:
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        tag->style.displayOuter = DISPLAY_OUTER_NONE;
        break;
    /* A stylesheet <link> is given a text child holding its fetched CSS
       (collect_stylesheet() in src/html/parser.c), the same shape a <style> tag's
       own text child has -- so it needs the same display: none, or that CSS text
       paints as ordinary page content. */
    case HTML_ELEMENT_LINK:
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        tag->style.displayOuter = DISPLAY_OUTER_NONE;
        break;
    case HTML_ELEMENT_A:
        if (dom_attr_find(tag->element.attrs, "href")) /* without one it is no link */
        {
            tag->style.color = (SDL_Color){0, 0, 238, 255};
            tag->style.underline = true;
        }
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_H1:
        set_heading(tag, 2, 0.67);
        break;
    case HTML_ELEMENT_H2:
        set_heading(tag, 1.5, 0.83);
        break;
    case HTML_ELEMENT_H3:
        set_heading(tag, 1.17, 1);
        break;
    case HTML_ELEMENT_H4:
        set_heading(tag, 1, 1.33);
        break;
    case HTML_ELEMENT_H5:
        set_heading(tag, 0.83, 1.67);
        break;
    case HTML_ELEMENT_H6:
        set_heading(tag, 0.67, 2.33);
        break;
    case HTML_ELEMENT_B:
    case HTML_ELEMENT_STRONG:
        tag->style.fontweight = make_css_length(700, CSS_PX);
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_P:
        set_block_margin(tag, 1);
        break;
    case HTML_ELEMENT_UL:
    case HTML_ELEMENT_OL:
        if (!is_inside_list(tag))
            set_block_margin(tag, 1);
        tag->style.paddingleft = make_css_length(40, CSS_PX);
        break;
    case HTML_ELEMENT_BODY:
        tag->style.marginleft = tag->style.marginright = make_css_length(8, CSS_PX);
        tag->style.margintop = tag->style.marginbottom = make_css_length(8, CSS_PX);
        break;
    case HTML_ELEMENT_BUTTON:
        tag->style.borderBox = true;
        for (int side = 0; side < boxSides; side++)
            set_border(tag, side, 1, (SDL_Color){129, 127, 132, 255});
        tag->style.paddingleft = tag->style.paddingright = make_css_length(5, CSS_PX);
        tag->style.paddingtop = tag->style.paddingbottom = make_css_length(2, CSS_PX);
        tag->style.background = (SDL_Color){239, 239, 239, 255};
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW_ROOT;
        break;
    case HTML_ELEMENT_SPAN:
    case HTML_ELEMENT_I:
    case HTML_ELEMENT_EM:
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_U:
        tag->style.underline = true;
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_TR:
        tag->style.displayOuter = DISPLAY_OUTER_BLOCK;
        tag->style.displayInner = DISPLAY_INNER_FLEX;
        break;
    case HTML_ELEMENT_HR:
        tag->style.height = make_css_length(1, CSS_PX);
        tag->style.margintop = make_css_length(8, CSS_PX);
        tag->style.marginbottom = make_css_length(8, CSS_PX);
        tag->style.background = (SDL_Color){180, 180, 180, 255};
        break;
    case HTML_ELEMENT_SMALL:
        tag->style.fontsize = make_css_length(computed_font_size(tag->parent) * 0.83, CSS_PX);
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_INPUT:
    case HTML_ELEMENT_SELECT:
    case HTML_ELEMENT_TEXTAREA:
        for (int side = 0; side < boxSides; side++)
            set_border(tag, side, 1, (SDL_Color){129, 127, 132, 255});
        tag->style.paddingleft = make_css_length(6, CSS_PX);
        tag->style.paddingtop = make_css_length(2, CSS_PX);
        tag->style.paddingright = make_css_length(6, CSS_PX);
        tag->style.paddingbottom = make_css_length(2, CSS_PX);
        tag->style.background = (SDL_Color){255, 255, 255, 255};
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_LABEL:
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_BLOCKQUOTE:
        set_border(tag, SIDE_LEFT, 3, (SDL_Color){180, 180, 180, 255});
        tag->style.paddingleft = make_css_length(9, CSS_PX);
        tag->style.margintop = make_css_length(16, CSS_PX);
        tag->style.marginbottom = make_css_length(16, CSS_PX);
        tag->style.color = (SDL_Color){90, 90, 90, 255};
        break;
    case HTML_ELEMENT_PRE:
        tag->style.background = (SDL_Color){240, 240, 240, 255};
        for (int side = 0; side < boxSides; side++)
            set_border(tag, side, 1, (SDL_Color){180, 180, 180, 255});
        tag->style.paddingleft = tag->style.paddingright = make_css_length(9, CSS_PX);
        tag->style.paddingtop = tag->style.paddingbottom = make_css_length(9, CSS_PX);
        tag->style.margintop = make_css_length(16, CSS_PX);
        tag->style.marginbottom = make_css_length(16, CSS_PX);
        break;
    case HTML_ELEMENT_CODE:
        tag->style.background = (SDL_Color){240, 240, 240, 255};
        tag->style.paddingleft = make_css_length(4, CSS_PX);
        tag->style.paddingright = make_css_length(4, CSS_PX);
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    /* What these do not say about their size, layout knows: see natural_size() in
       src/html/layout.c. */
    case HTML_ELEMENT_IMG:
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.width = size_attr(tag, "width");
        tag->style.height = size_attr(tag, "height");
        if (tag->element.html.img.pixelWidth == picture_failed)
            set_placeholder(tag);
        break;
    case HTML_ELEMENT_SVG:
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.width = size_attr(tag, "width");
        tag->style.height = size_attr(tag, "height");
        break;
    case HTML_ELEMENT_CANVAS:
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        set_placeholder(tag);
        break;
    case HTML_ELEMENT_IFRAME:
    case HTML_ELEMENT_VIDEO:
    case HTML_ELEMENT_AUDIO:
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        set_placeholder(tag);
        break;
    case HTML_ELEMENT_SUMMARY:
        tag->style.marker = true;
        break;
    case HTML_ELEMENT_DETAILS:
    case HTML_ELEMENT_HTML:
    case HTML_ELEMENT_LI:
    case HTML_ELEMENT_TITLE:
    case HTML_ELEMENT_BR:
    case HTML_ELEMENT_DOCTYPE:
        break;
    }

    /* Custom properties first, since any other declaration may use them in a var().
       Within each kind weakest first, each overwriting the one before: matched rules,
       then inline style="...", then the !important ones of both, in that same order.
       The attribute's value need not be NUL-terminated: parse_css_properties only
       ever reads content[ind..ind+len). */
    static const css_pass passes[] = {
        {.custom = true, .important = false}, {.custom = true, .important = true},
        {.custom = false, .important = false}, {.custom = false, .important = true}};
    const dom_attr *styleAttr = dom_attr_find(tag->element.attrs, "style");
    for (size_t i = 0; i < sizeof(passes) / sizeof(*passes); i++)
    {
        for (const css_content_node *rule = tag->element.styleContentNodes; rule; rule = rule->next)
            parse_css_properties(tag, rule->content, 0, rule->len, passes[i], fontCache);
        if (styleAttr)
            parse_css_properties(tag, slice_ptr(styleAttr->value), 0, (int)slice_len(styleAttr->value), passes[i], fontCache);
    }
}

/* Makes tag's ::before or ::after a real element, its first or last child, if the
   rules matched for it give it text. Everything after this stage then treats it like
   any other. It takes over *rules. */
static void css_generate(dom_node *tag, css_content_node **rules, bool before, css_font_cache *fontCache)
{
    if (!*rules)
        return;

    /* calloc, not DBJ_CALLOC: dom_free() frees nodes with free(). */
    dom_node *made = calloc(1, sizeof(*made));
    if (!made)
    {
        DBJ_FATAL_LOG("Out of memory: css_generate");
        exit(1);
    }
    made->kind = DOM_ELEMENT;
    made->element.name = before ? slice_make(8, "::before") : slice_make(7, "::after");
    made->element.generated = true;
    made->element.styleContentNodes = *rules;
    *rules = nullptr;

    made->parent = tag; /* not linked in yet: parse_style() only looks upwards */
    parse_style(made, fontCache);
    made->parent = nullptr;
    if (!made->first)
    {
        dom_free(made);
        return;
    }

    dom_append(tag, made);
    if (before && made->prev)
    {
        made->prev->next = nullptr;
        tag->last = made->prev;
        made->prev = nullptr;
        made->next = tag->first;
        tag->first->prev = made;
        tag->first = made;
    }
}

void parse_css(dom_node *DOM, css_font_cache *fontCache)
{
    if (!DOM)
        return;
    parse_style(DOM, fontCache);
    if (DOM->kind == DOM_ELEMENT)
    {
        css_generate(DOM, &DOM->element.beforeContentNodes, true, fontCache);
        css_generate(DOM, &DOM->element.afterContentNodes, false, fontCache);
    }
    if (DOM->first)
        parse_css(DOM->first, fontCache);
    if (DOM->next)
        parse_css(DOM->next, fontCache);
}
