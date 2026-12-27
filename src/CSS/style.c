#include "CSS/style.h"
#include "HTML/dom_node.h"
#include "renderer/renderer.h"
#include "utils/dbj_browser_log.h"

#include <stdlib.h>

/* A plain HTML sizing attribute (svg/canvas's own "width"/"height",
   not CSS): the leading run of digits, or fallback when the
   attribute is absent or has no leading digits. A width/height is
   always short, so truncating a longer value still leaves no leading
   digits to parse -- same graceful-degradation shape as
   html_element_make()'s own tag-name buffer. */
static int intrinsicSizeAttr(const dom_node *tag, const char *name, int fallback)
{
    const dom_attr *attr = dom_attr_find(tag->element.attrs, name);
    if (!attr)
        return fallback;

    char buf[16] = {0};
    size_t copyLen = slice_len(attr->value) < sizeof(buf) - 1 ? slice_len(attr->value) : sizeof(buf) - 1;
    memcpy(buf, slice_ptr(attr->value), copyLen);

    char *end = nullptr;
    long parsed = strtol(buf, &end, 10);
    return (end != buf && parsed > 0) ? (int)parsed : fallback;
}

static double computedFontSize(const dom_node *tag)
{
    if (!tag)
        return 16;

    double parentFontSize = computedFontSize(tag->parent);
    CSSLength size = tag->style.fontsize;
    if (cssLengthIsAuto(size))
        return parentFontSize;

    return cssLengthToPixels(size, parentFontSize, WINDOW_W, WINDOW_H,
                             parentFontSize, 16);
}

/* A plain number is inherited as it is, for the child to apply to its own font size;
   anything else as the pixels it came to here. */
static CSSLength computedLineHeight(const dom_node *tag)
{
    CSSLength lineHeight = tag->style.lineheight;
    if (cssLengthIsAuto(lineHeight) || lineHeight.unit == CSS_NUMBER)
        return lineHeight;

    double fontSize = computedFontSize(tag);
    return makeCSSLength(cssLengthToPixels(lineHeight, fontSize, WINDOW_W,
                                           WINDOW_H, fontSize, 16), CSS_PX);
}

static CSSLength computedLetterSpacing(const dom_node *tag)
{
    double fontSize = computedFontSize(tag);
    return makeCSSLength(cssLengthToPixels(tag->style.letterSpacing, fontSize, WINDOW_W,
                                           WINDOW_H, fontSize, 16), CSS_PX);
}

Styles css_inherited_style(const dom_node *tag)
{
    const dom_node *parent = tag->parent;
    if (!parent)
        return (Styles){
            .color = {0, 0, 0, 255},
            .fontsize = makeCSSLength(16, CSS_PX),
            .lineheight = makeCSSLength(0, CSS_AUTO),
            .letterSpacing = makeCSSLength(0, CSS_PX),
            .textalign = makeCSSLength(0, CSS_PX)};
    return (Styles){
        .color = parent->style.color,
        .fontsize = makeCSSLength(computedFontSize(parent), CSS_PX),
        .fontweight = parent->style.fontweight,
        .lineheight = computedLineHeight(parent),
        .letterSpacing = computedLetterSpacing(parent),
        .textalign = parent->style.textalign,
        .hidden = parent->style.hidden};
}

/* Firefox's margin above and below a block, in its own font size. */
static void setBlockMargin(dom_node *tag, double em)
{
    tag->style.margintop = makeCSSLength(em, CSS_EM);
    tag->style.marginbottom = makeCSSLength(em, CSS_EM);
}

static void setHeading(dom_node *tag, double fontEm, double marginEm)
{
    tag->style.fontsize = makeCSSLength(fontEm, CSS_EM);
    tag->style.fontweight = makeCSSLength(700, CSS_PX);
    setBlockMargin(tag, marginEm);
}

static bool isInsideList(const dom_node *tag)
{
    for (const dom_node *node = tag->parent; node; node = node->parent)
        if (node->element.html.enum_ == HTML_ELEMENT_UL || node->element.html.enum_ == HTML_ELEMENT_OL)
            return true;
    return false;
}

void parseStyle(dom_node *tag)
{
    tag->style = css_inherited_style(tag);
    tag->style.opacity = 1;
    tag->style.width = makeCSSLength(0, CSS_AUTO);

    tag->style.displayInner = DISPLAY_INNER_FLOW;
    tag->style.displayOuter = DISPLAY_OUTER_BLOCK;
    tag->style.rowGap = makeCSSLength(0, CSS_PX);
    tag->style.columnGap = makeCSSLength(0, CSS_PX);
    tag->style.flexDirection = 0;
    tag->style.flexWrap = 0;
    tag->style.marginleft = makeCSSLength(0, CSS_PX);
    tag->style.marginright = makeCSSLength(0, CSS_PX);
    tag->style.margintop = makeCSSLength(0, CSS_PX);
    tag->style.marginbottom = makeCSSLength(0, CSS_PX);
    tag->style.fitContent = 0;

    tag->style.paddingleft = makeCSSLength(0, CSS_PX);
    tag->style.paddingright = makeCSSLength(0, CSS_PX);
    tag->style.paddingtop = makeCSSLength(0, CSS_PX);
    tag->style.paddingbottom = makeCSSLength(0, CSS_PX);

    /* Everything below reads tag->element.*: a DOM_TEXT node's union arm is .text, not
       .element, so touching it here would be the "element.name of a text node is
       garbage" hazard dom_node.h's own comment warns about. A text node always had
       HTML_ELEMENT_UNKNOWN in the old TagNode-based code too (an element-only field,
       zero-initialized for a text node), and UNKNOWN is this switch's own no-op case --
       so skipping the block outright for DOM_TEXT is the same outcome, just reached
       safely instead of by accident. */
    if (tag->kind != DOM_ELEMENT)
        return;

    if (tag->element.generated)
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;

    // Roadmap step 3 of architecture/feasible/html_element/html_element.md: switches
    // on tag->element.html.enum_ (built once per dom_node, by dom_parse())
    // instead of repeating a tag->name strcasecmp
    // chain. No default case: -Wswitch-enum makes a kind nothing here
    // handles yet a build break. A kind with no special styling --
    // UNKNOWN (any tag htmlElementFromName doesn't recognize), and
    // link/html/li/title/br/!doctype, none of which this chain
    // special-cased before either -- just breaks, leaving the default
    // style set above untouched.
    switch (tag->element.html.enum_)
    {
    case HTML_ELEMENT_UNKNOWN:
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
        setHeading(tag, 2, 0.67);
        break;
    case HTML_ELEMENT_H2:
        setHeading(tag, 1.5, 0.83);
        break;
    case HTML_ELEMENT_H3:
        setHeading(tag, 1.17, 1);
        break;
    case HTML_ELEMENT_H4:
        setHeading(tag, 1, 1.33);
        break;
    case HTML_ELEMENT_H5:
        setHeading(tag, 0.83, 1.67);
        break;
    case HTML_ELEMENT_H6:
        setHeading(tag, 0.67, 2.33);
        break;
    case HTML_ELEMENT_B:
    case HTML_ELEMENT_STRONG:
        tag->style.fontweight = makeCSSLength(700, CSS_PX);
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_P:
        setBlockMargin(tag, 1);
        break;
    case HTML_ELEMENT_UL:
    case HTML_ELEMENT_OL:
        if (!isInsideList(tag))
            setBlockMargin(tag, 1);
        tag->style.paddingleft = makeCSSLength(40, CSS_PX);
        break;
    case HTML_ELEMENT_BODY:
        tag->style.marginleft = tag->style.marginright = makeCSSLength(8, CSS_PX);
        tag->style.margintop = tag->style.marginbottom = makeCSSLength(8, CSS_PX);
        break;
    case HTML_ELEMENT_BUTTON:
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.paddingleft = makeCSSLength(6, CSS_PX);
        tag->style.paddingtop = makeCSSLength(1, CSS_PX);
        tag->style.paddingright = makeCSSLength(6, CSS_PX);
        tag->style.paddingbottom = makeCSSLength(1, CSS_PX);
        tag->style.background = (SDL_Color){239, 239, 239, 255};
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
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
        tag->style.height = makeCSSLength(1, CSS_PX);
        tag->style.margintop = makeCSSLength(8, CSS_PX);
        tag->style.marginbottom = makeCSSLength(8, CSS_PX);
        tag->style.background = (SDL_Color){180, 180, 180, 255};
        break;
    case HTML_ELEMENT_SMALL:
        tag->style.fontsize = makeCSSLength(computedFontSize(tag->parent) * 0.83, CSS_PX);
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_INPUT:
    case HTML_ELEMENT_SELECT:
    case HTML_ELEMENT_TEXTAREA:
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.paddingleft = makeCSSLength(6, CSS_PX);
        tag->style.paddingtop = makeCSSLength(2, CSS_PX);
        tag->style.paddingright = makeCSSLength(6, CSS_PX);
        tag->style.paddingbottom = makeCSSLength(2, CSS_PX);
        tag->style.background = (SDL_Color){255, 255, 255, 255};
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_LABEL:
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_BLOCKQUOTE:
        tag->style.borderleft = makeCSSLength(3, CSS_PX);
        tag->style.paddingleft = makeCSSLength(12, CSS_PX);
        tag->style.margintop = makeCSSLength(16, CSS_PX);
        tag->style.marginbottom = makeCSSLength(16, CSS_PX);
        tag->style.color = (SDL_Color){90, 90, 90, 255};
        break;
    case HTML_ELEMENT_PRE:
        tag->style.background = (SDL_Color){240, 240, 240, 255};
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.paddingleft = makeCSSLength(10, CSS_PX);
        tag->style.paddingright = makeCSSLength(10, CSS_PX);
        tag->style.paddingtop = makeCSSLength(10, CSS_PX);
        tag->style.paddingbottom = makeCSSLength(10, CSS_PX);
        tag->style.margintop = makeCSSLength(16, CSS_PX);
        tag->style.marginbottom = makeCSSLength(16, CSS_PX);
        break;
    case HTML_ELEMENT_CODE:
        tag->style.background = (SDL_Color){240, 240, 240, 255};
        tag->style.paddingleft = makeCSSLength(4, CSS_PX);
        tag->style.paddingright = makeCSSLength(4, CSS_PX);
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        break;
    case HTML_ELEMENT_IMG:
        // No actual image rendering yet (architecture/feasible/supported_markup/supported_markup.md,
        // uid 23): collectImageSize() in parser.c already read the real decoded
        // size into imagePixelWidth/imagePixelHeight when render_images is on in
        // speculator.ini. Fall back to the generic replaced-element placeholder
        // size when it is off, there is no "src", or the fetch/decode failed.
        tag->style.width = makeCSSLength(tag->element.html.img.pixelWidth > 0 ? tag->element.html.img.pixelWidth : 300, CSS_PX);
        tag->style.height = makeCSSLength(tag->element.html.img.pixelHeight > 0 ? tag->element.html.img.pixelHeight : 150, CSS_PX);
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.background = (SDL_Color){240, 240, 240, 255};
        break;
    case HTML_ELEMENT_SVG:
    case HTML_ELEMENT_CANVAS:
        // No embedded-content rendering of any kind (architecture/feasible/supported_markup/supported_markup.md,
        // uid 29), but unlike img's fetched content, both elements declare their
        // own size right on the tag: their "width"/"height" HTML attributes give
        // the box its real intrinsic dimensions, falling back to the generic
        // replaced-element default (300x150, also both elements' own spec
        // default) when either attribute is missing.
        tag->style.width = makeCSSLength(intrinsicSizeAttr(tag, "width", 300), CSS_PX);
        tag->style.height = makeCSSLength(intrinsicSizeAttr(tag, "height", 150), CSS_PX);
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.background = (SDL_Color){240, 240, 240, 255};
        break;
    case HTML_ELEMENT_IFRAME:
    case HTML_ELEMENT_VIDEO:
    case HTML_ELEMENT_AUDIO:
        // No embedded-content rendering of any kind (architecture/feasible/supported_markup/supported_markup.md,
        // uid 29): the CSS default-replaced-element size (300x150) stands in for
        // whatever content would normally size the box, so it still shows as a box.
        tag->style.width = makeCSSLength(300, CSS_PX);
        tag->style.height = makeCSSLength(150, CSS_PX);
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.background = (SDL_Color){240, 240, 240, 255};
        break;
    case HTML_ELEMENT_LINK:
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
       The attribute's value need not be NUL-terminated: parseCSSProperties only
       ever reads content[ind..ind+len). */
    static const css_pass passes[] = {
        {.custom = true, .important = false}, {.custom = true, .important = true},
        {.custom = false, .important = false}, {.custom = false, .important = true}};
    const dom_attr *styleAttr = dom_attr_find(tag->element.attrs, "style");
    for (size_t i = 0; i < sizeof(passes) / sizeof(*passes); i++)
    {
        for (const ContentNode *rule = tag->element.styleContentNodes; rule; rule = rule->next)
            parseCSSProperties(tag, rule->content, 0, rule->len, passes[i]);
        if (styleAttr)
            parseCSSProperties(tag, slice_ptr(styleAttr->value), 0, (int)slice_len(styleAttr->value), passes[i]);
    }
}

/* Makes tag's ::before or ::after a real element, its first or last child, if the
   rules matched for it give it text. Everything after this stage then treats it like
   any other. It takes over *rules. */
static void css_generate(dom_node *tag, ContentNode **rules, bool before)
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

    made->parent = tag; /* not linked in yet: parseStyle() only looks upwards */
    parseStyle(made);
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

void parseCSS(dom_node *DOM)
{
    if (!DOM)
        return;
    parseStyle(DOM);
    if (DOM->kind == DOM_ELEMENT)
    {
        css_generate(DOM, &DOM->element.beforeContentNodes, true);
        css_generate(DOM, &DOM->element.afterContentNodes, false);
    }
    if (DOM->first)
        parseCSS(DOM->first);
    if (DOM->next)
        parseCSS(DOM->next);
}
