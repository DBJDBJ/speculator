#include "CSS/style.h"
#include "HTML/parser.h"
#include "renderer/renderer.h"

#include <stdlib.h>

static int isStyle(const char *source, int offset)
{
    return strncmp(source + offset, "style=\"", 7) == 0;
}

/* A plain HTML sizing attribute (svg/canvas's own "width"/"height",
   not CSS): the leading run of digits, or fallback when the
   attribute is absent or has no leading digits. */
static int intrinsicSizeAttr(const TagNode *tag, char *name, int fallback)
{
    char *value = getFromHashmap(tag->attributes, name);
    if (!value)
        return fallback;

    char *end = nullptr;
    long parsed = strtol(value, &end, 10);
    return (end != value && parsed > 0) ? (int)parsed : fallback;
}

static double computedFontSize(const TagNode *tag)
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

static CSSLength computedLineHeight(const TagNode *tag)
{
    CSSLength lineHeight = tag->style.lineheight;
    if (cssLengthIsAuto(lineHeight))
        return lineHeight;

    double fontSize = computedFontSize(tag);
    return makeCSSLength(cssLengthToPixels(lineHeight, fontSize, WINDOW_W,
                                           WINDOW_H, fontSize, 16), CSS_PX);
}

void parseStyle(TagNode *tag)
{
    tag->style = (Styles){};
    if (tag->parent)
    {
        tag->style.color = tag->parent->style.color;
        tag->style.fontsize = makeCSSLength(computedFontSize(tag->parent), CSS_PX);
        tag->style.fontweight = tag->parent->style.fontweight;
        tag->style.textalign = tag->parent->style.textalign;
        tag->style.lineheight = computedLineHeight(tag->parent);
    }
    else
    {
        tag->style.color = (SDL_Color){20, 20, 20, 255};
        tag->style.fontsize = makeCSSLength(BORDER_ICON_H + 1, CSS_PX);
        tag->style.textalign = makeCSSLength(0, CSS_PX);
    }

    tag->style.width = makeCSSLength(0, CSS_AUTO);

    tag->style.displayInner = DISPLAY_INNER_FLOW;
    tag->style.displayOuter = DISPLAY_OUTER_BLOCK;
    tag->style.gap = makeCSSLength(0, CSS_PX);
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

    if (tag->name && strcasecmp(tag->name, "head") == 0)
    {
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        tag->style.displayOuter = DISPLAY_OUTER_NONE;
    }
    else if (tag->name && strcasecmp(tag->name, "style") == 0)
    {
        tag->style.displayInner = DISPLAY_INNER_FLOW;
        tag->style.displayOuter = DISPLAY_OUTER_NONE;
    }
    else if (tag->name && strcasecmp(tag->name, "script") == 0)
    {
        tag->style.displayInner = DISPLAY_INNER_FLOW;

        tag->style.displayOuter = DISPLAY_OUTER_NONE;
    }
    else if (tag->name && strcasecmp(tag->name, "a") == 0)
    {
        tag->style.color = (SDL_Color){50, 50, 255, 255};
        tag->style.fontweight = makeCSSLength(400, CSS_PX);
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
    }
    else if (tag->name && strcasecmp(tag->name, "h1") == 0)
    {
        tag->style.fontsize = makeCSSLength(25, CSS_PX);
        tag->style.fontweight = makeCSSLength(500, CSS_PX);
    }
    else if (tag->name && strcasecmp(tag->name, "h2") == 0)
    {
        tag->style.fontsize = makeCSSLength(23, CSS_PX);
        tag->style.fontweight = makeCSSLength(400, CSS_PX);
    }
    else if (tag->name && strcasecmp(tag->name, "h3") == 0)
    {
        tag->style.fontsize = makeCSSLength(21, CSS_PX);
        tag->style.fontweight = makeCSSLength(400, CSS_PX);
    }
    else if (tag->name && strcasecmp(tag->name, "h4") == 0)
    {
        tag->style.fontsize = makeCSSLength(18, CSS_PX);
        tag->style.fontweight = makeCSSLength(400, CSS_PX);
    }
    else if (tag->name && strcasecmp(tag->name, "h5") == 0)
    {
        tag->style.fontsize = makeCSSLength(16, CSS_PX);
        tag->style.fontweight = makeCSSLength(400, CSS_PX);
    }
    else if (tag->name && strcasecmp(tag->name, "h6") == 0)
    {
        tag->style.fontsize = makeCSSLength(14, CSS_PX);
        tag->style.fontweight = makeCSSLength(400, CSS_PX);
    }
    else if (tag->name && (strcasecmp(tag->name, "b") == 0 || strcasecmp(tag->name, "strong") == 0))
    {
        tag->style.fontweight = makeCSSLength(700, CSS_PX);
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
    }
    else if (tag->name && strcasecmp(tag->name, "p") == 0)
    {
        tag->style.margintop = makeCSSLength(16, CSS_PX);
        tag->style.marginbottom = makeCSSLength(16, CSS_PX);
    }
    else if (tag->name && strcasecmp(tag->name, "button") == 0)
    {
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.paddingleft = makeCSSLength(6, CSS_PX);
        tag->style.paddingtop = makeCSSLength(1, CSS_PX);
        tag->style.paddingright = makeCSSLength(6, CSS_PX);
        tag->style.paddingbottom = makeCSSLength(1, CSS_PX);
        tag->style.background = (SDL_Color){239, 239, 239, 255};
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
    }
    else if (tag->name && (!strcasecmp(tag->name, "span") || !strcasecmp(tag->name, "i") || !strcasecmp(tag->name, "em") || !strcasecmp(tag->name, "u")))
    {
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
    }
    else if (tag->name && strcasecmp(tag->name, "tr") == 0)
    {
        tag->style.displayOuter = DISPLAY_OUTER_BLOCK;
        tag->style.displayInner = DISPLAY_INNER_FLEX;
    }
    else if (tag->name && strcasecmp(tag->name, "li") == 0)
    {
        tag->style.paddingtop = makeCSSLength(10, CSS_PX);
        tag->style.paddingbottom = makeCSSLength(10, CSS_PX);
        tag->style.paddingleft = makeCSSLength(20, CSS_PX);
    }
    else if (tag->name && strcasecmp(tag->name, "hr") == 0)
    {
        tag->style.height = makeCSSLength(1, CSS_PX);
        tag->style.margintop = makeCSSLength(8, CSS_PX);
        tag->style.marginbottom = makeCSSLength(8, CSS_PX);
        tag->style.background = (SDL_Color){180, 180, 180, 255};
    }
    else if (tag->name && strcasecmp(tag->name, "small") == 0)
    {
        tag->style.fontsize = makeCSSLength(computedFontSize(tag->parent) * 0.83, CSS_PX);
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
    }
    else if (tag->name && (strcasecmp(tag->name, "input") == 0 || strcasecmp(tag->name, "select") == 0 || strcasecmp(tag->name, "textarea") == 0))
    {
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.paddingleft = makeCSSLength(6, CSS_PX);
        tag->style.paddingtop = makeCSSLength(2, CSS_PX);
        tag->style.paddingright = makeCSSLength(6, CSS_PX);
        tag->style.paddingbottom = makeCSSLength(2, CSS_PX);
        tag->style.background = (SDL_Color){255, 255, 255, 255};
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
    }
    else if (tag->name && strcasecmp(tag->name, "label") == 0)
    {
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
    }
    else if (tag->name && strcasecmp(tag->name, "blockquote") == 0)
    {
        tag->style.borderleft = makeCSSLength(3, CSS_PX);
        tag->style.paddingleft = makeCSSLength(12, CSS_PX);
        tag->style.margintop = makeCSSLength(16, CSS_PX);
        tag->style.marginbottom = makeCSSLength(16, CSS_PX);
        tag->style.color = (SDL_Color){90, 90, 90, 255};
    }
    else if (tag->name && strcasecmp(tag->name, "pre") == 0)
    {
        tag->style.background = (SDL_Color){240, 240, 240, 255};
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.paddingleft = makeCSSLength(10, CSS_PX);
        tag->style.paddingright = makeCSSLength(10, CSS_PX);
        tag->style.paddingtop = makeCSSLength(10, CSS_PX);
        tag->style.paddingbottom = makeCSSLength(10, CSS_PX);
        tag->style.margintop = makeCSSLength(16, CSS_PX);
        tag->style.marginbottom = makeCSSLength(16, CSS_PX);
    }
    else if (tag->name && strcasecmp(tag->name, "code") == 0)
    {
        tag->style.background = (SDL_Color){240, 240, 240, 255};
        tag->style.paddingleft = makeCSSLength(4, CSS_PX);
        tag->style.paddingright = makeCSSLength(4, CSS_PX);
        tag->style.displayOuter = DISPLAY_OUTER_INLINE;
        tag->style.displayInner = DISPLAY_INNER_FLOW;
    }
    else if (tag->name && strcasecmp(tag->name, "img") == 0)
    {
        // No actual image rendering yet (architecture/feasible/supported_markup.md,
        // uid 23): collectImageSize() in parser.c already read the real decoded
        // size into imagePixelWidth/imagePixelHeight when render_images is on in
        // speculator.ini. Fall back to the generic replaced-element placeholder
        // size when it is off, there is no "src", or the fetch/decode failed.
        tag->style.width = makeCSSLength(tag->imagePixelWidth > 0 ? tag->imagePixelWidth : 300, CSS_PX);
        tag->style.height = makeCSSLength(tag->imagePixelHeight > 0 ? tag->imagePixelHeight : 150, CSS_PX);
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.background = (SDL_Color){240, 240, 240, 255};
    }
    else if (tag->name && (strcasecmp(tag->name, "svg") == 0 || strcasecmp(tag->name, "canvas") == 0))
    {
        // No embedded-content rendering of any kind (architecture/feasible/supported_markup.md,
        // uid 29), but unlike img's fetched content, both elements declare their
        // own size right on the tag: their "width"/"height" HTML attributes give
        // the box its real intrinsic dimensions, falling back to the generic
        // replaced-element default (300x150, also both elements' own spec
        // default) when either attribute is missing.
        tag->style.width = makeCSSLength(intrinsicSizeAttr(tag, "width", 300), CSS_PX);
        tag->style.height = makeCSSLength(intrinsicSizeAttr(tag, "height", 150), CSS_PX);
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.background = (SDL_Color){240, 240, 240, 255};
    }
    else if (tag->name && (strcasecmp(tag->name, "iframe") == 0 || strcasecmp(tag->name, "video") == 0 ||
                           strcasecmp(tag->name, "audio") == 0))
    {
        // No embedded-content rendering of any kind (architecture/feasible/supported_markup.md,
        // uid 29): the CSS default-replaced-element size (300x150) stands in for
        // whatever content would normally size the box, so it still shows as a box.
        tag->style.width = makeCSSLength(300, CSS_PX);
        tag->style.height = makeCSSLength(150, CSS_PX);
        tag->style.border = makeCSSLength(1, CSS_PX);
        tag->style.background = (SDL_Color){240, 240, 240, 255};
    }

    ContentNode *cnode = tag->styleContentNodes;
    while (cnode)
    {
        parseCSSProperties(tag, cnode->content, 0, cnode->len);
        cnode = cnode->next;
    }

    int isInside = 0;
    int ind = 0;
    size_t ln = strlen(tag->content);
    while (!isInside && ind + 6 < ln)
    {
        if (isStyle(tag->content, ind))
        {
            isInside = 1;
            ind += 7;
            break;
        }
        ind++;
    }

    if (!isInside)
        return;

    int len = ind;
    while (tag->content[len] != '"' && tag->content[len] != '\0')
    {
        len++;
    }

    parseCSSProperties(tag, tag->content, ind, len - ind);
}

void parseCSS(TagNode *DOM)
{
    if (!DOM)
        return;
    if (DOM->content)
        parseStyle(DOM);
    if (DOM->child)
        parseCSS(DOM->child);
    if (DOM->next)
        parseCSS(DOM->next);
}
