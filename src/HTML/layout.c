#include "HTML/formatting.h"
#include "HTML/dom_node.h"
#include "renderer/renderer.h"

#include <math.h>

static double tagFontSizePx(const dom_node *tag)
{
    if (!tag)
        return 16;

    double parentFontSize = tagFontSizePx(tag->parent);
    CSSLength size = tag->style.fontsize;
    if (cssLengthIsAuto(size))
        return parentFontSize;

    return cssLengthToPixels(size, parentFontSize, WINDOW_W, WINDOW_H,
                             parentFontSize, 16);
}

double tagLengthPx(const dom_node *tag, CSSLength length, const char *property)
{
    if (!tag)
        return 0;

    double parentFontSize = tagFontSizePx(tag->parent);
    double basis = !strcmp(property, "fontsize") ? parentFontSize : WINDOW_W;

    /* em is this element's own font size, except where that is what is being set. */
    double fontSize = !strcmp(property, "fontsize") ? parentFontSize : tagFontSizePx(tag);
    return cssLengthToPixels(length, basis, WINDOW_W, WINDOW_H, fontSize, 16);
}

int cssLengthHasNumericValue(CSSLength length)
{
    switch (length.unit)
    {
    case CSS_PX:
    case CSS_PERCENT:
    case CSS_VW:
    case CSS_VH:
    case CSS_EM:
    case CSS_REM:
    case CSS_PT:
    case CSS_NUMBER:
    case CSS_CALC:
        return 1;
    case CSS_AUTO:
    case CSS_FIT_CONTENT:
    case CSS_MIN_CONTENT:
    case CSS_MAX_CONTENT:
        return 0;
    }

    return 0;
}

/* The nearest box around node that stands for an element, not an anonymous wrapper. */
static const LayoutNode *containingBox(const LayoutNode *node)
{
    const LayoutNode *box = node->parent;
    while (box && !box->tag)
        box = box->parent;
    return box;
}

/* 0 while box is being measured to fit its content: its own width is not known yet. */
double boxContentWidth(const LayoutNode *box)
{
    double width = box->layout.w - BOXPX(box, paddingleft) - BOXPX(box, paddingright);
    return width > 0 ? width : 0;
}

static double containingWidth(const LayoutNode *node)
{
    const LayoutNode *box = containingBox(node);
    return box ? boxContentWidth(box) : WINDOW_W;
}

static bool hasPercent(CSSLength length)
{
    return length.unit == CSS_PERCENT || (length.unit == CSS_CALC && length.calc.percent != 0);
}

double boxLengthPx(const LayoutNode *node, CSSLength length)
{
    return cssLengthToPixels(length, hasPercent(length) ? containingWidth(node) : 0,
                             WINDOW_W, WINDOW_H, tagFontSizePx(node->tag), 16);
}

/* A width or height as written, to the size of the whole box. */
static double wholeBox(const LayoutNode *node, double size, double padding)
{
    if (!node->tag->style.borderBox)
        return size + padding;
    return size > padding ? size : padding;
}

static double horizontalPadding(const LayoutNode *node)
{
    return BOXPX(node, paddingleft) + BOXPX(node, paddingright);
}

static double verticalPadding(const LayoutNode *node)
{
    return BOXPX(node, paddingtop) + BOXPX(node, paddingbottom);
}

/* A percentage of a width that is still being measured counts as not set. */
static bool widthIsKnown(const LayoutNode *node, CSSLength length)
{
    return cssLengthHasNumericValue(length) && (!hasPercent(length) || containingWidth(node) > 0);
}

double boxClampWidth(const LayoutNode *node, double width)
{
    if (!widthIsKnown(node, node->tag->style.maxWidth))
        return width;
    double limit = wholeBox(node, BOXPX(node, maxWidth), horizontalPadding(node));
    return width < limit ? width : limit;
}

bool boxHeight(const LayoutNode *node, double *height)
{
    CSSLength length = node->tag->style.height;
    if (!cssLengthHasNumericValue(length))
        return false;

    /* A percentage needs a box around it whose own height does not depend on its content. */
    double basis = WINDOW_H;
    const LayoutNode *box = containingBox(node);
    if (hasPercent(length) && box)
    {
        if (!boxHeight(box, &basis))
            return false;
        basis -= verticalPadding(box);
    }
    double size = cssLengthToPixels(length, basis, WINDOW_W, WINDOW_H, tagFontSizePx(node->tag), 16);
    *height = wholeBox(node, size, verticalPadding(node));
    return true;
}

/* An image's decoded size, or the usual placeholder size when there is none. */
static bool imageNaturalSize(const dom_node *tag, double *width, double *height)
{
    if (tag->kind != DOM_ELEMENT || tag->element.html.enum_ != HTML_ELEMENT_IMG)
        return false;
    bool decoded = tag->element.html.img.pixelWidth > 0 && tag->element.html.img.pixelHeight > 0;
    *width = decoded ? tag->element.html.img.pixelWidth : 300;
    *height = decoded ? tag->element.html.img.pixelHeight : 150;
    return true;
}

/* The width this box has whatever its content and surroundings, before max-width. */
static bool boxWidth(const LayoutNode *node, double *width)
{
    double padding = horizontalPadding(node);
    double naturalWidth, naturalHeight, height;

    if (!node->tag->style.fitContent && widthIsKnown(node, node->tag->style.width))
        *width = wholeBox(node, BOXPX(node, width), padding);
    else if (!imageNaturalSize(node->tag, &naturalWidth, &naturalHeight))
        return false;
    else if (boxHeight(node, &height))
        *width = (height - verticalPadding(node)) * naturalWidth / naturalHeight + padding;
    else
        *width = naturalWidth + padding;
    return true;
}

bool boxHasOwnWidth(const LayoutNode *node)
{
    double ignored;
    return boxWidth(node, &ignored);
}

static bool isInLine(const LayoutNode *node)
{
    return node->parent && node->parent->type == LAYOUT_RUN;
}

/* The left margin; auto ones share the space left over, which centres the box. Inside a
   flex box or a line that space is not this box's to take. */
static double leftMargin(const LayoutNode *node)
{
    const Styles *style = &node->tag->style;
    const LayoutNode *box = containingBox(node);
    if (!cssLengthIsAuto(style->marginleft) || isInLine(node) || (box && box->tag->style.displayInner == DISPLAY_INNER_FLEX))
        return BOXPX(node, marginleft);

    double space = containingWidth(node) - node->layout.w - BOXPX(node, marginright);
    if (space <= 0)
        return 0;
    return cssLengthIsAuto(style->marginright) ? space / 2 : space;
}

/* Returns the content's height. With fitContent this also sets node's width. */
static double layoutContent(LayoutNode *node, int fitContent)
{
    if (node->tag->style.displayInner == DISPLAY_INNER_FLEX)
        return FlexLayout(node, fitContent);

    double width = 0, height = 0;
    BFCLayout(node->child, node->layout.x + BOXPX(node, paddingleft),
              node->layout.y + BOXPX(node, paddingtop), &width, &height, fitContent, 0);
    if (fitContent)
        node->layout.w = boxClampWidth(node, width + horizontalPadding(node));
    return height;
}

// borderBoxY is this box's final border-box top: the caller has already
// resolved margin collapsing with whatever came before, so this box's own
// margin-top is not added again here.
static void layoutBlock(LayoutNode *node, double x, double borderBoxY, int fitContent)
{
    double width;
    int fit = 0;
    if (boxWidth(node, &width))
        node->layout.w = boxClampWidth(node, width);
    else if (fitContent || node->tag->style.fitContent)
    {
        node->layout.w = 0;
        fit = 1;
    }
    else
    {
        width = containingWidth(node) - BOXPX(node, marginleft) - BOXPX(node, marginright);
        node->layout.w = boxClampWidth(node, width > 0 ? width : 0);
    }

    node->layout.x = x + (fit ? BOXPX(node, marginleft) : leftMargin(node));
    node->layout.y = borderBoxY;

    double contentHeight = layoutContent(node, fit);
    if (fit)
    {
        /* The width is known only now. Content that was measured wider than there is room
           for has to wrap, and content of a centred box has to move. */
        bool limited = widthIsKnown(node, node->tag->style.maxWidth);
        double room = containingWidth(node) - BOXPX(node, marginleft) - BOXPX(node, marginright);
        if (isInLine(node) && room > 0 && node->layout.w > room)
        {
            node->layout.w = room;
            limited = true;
        }
        double left = x + leftMargin(node);
        if (left != node->layout.x || limited)
        {
            node->layout.x = left;
            contentHeight = layoutContent(node, 0);
        }
    }

    double height, naturalWidth, naturalHeight;
    if (!boxHeight(node, &height))
    {
        height = verticalPadding(node);
        if (imageNaturalSize(node->tag, &naturalWidth, &naturalHeight))
            height += boxContentWidth(node) * naturalHeight / naturalWidth;
        else
            height += contentHeight;
    }
    if (!hasPercent(node->tag->style.minHeight))
    {
        double least = wholeBox(node, BOXPX(node, minHeight), verticalPadding(node));
        if (height < least)
            height = least;
    }
    node->layout.h = height;
}

static void setPixels(Layout *layout)
{
    layout->r.x = (int)lround(layout->x);
    layout->r.y = (int)lround(layout->y);
    layout->r.w = (int)lround(layout->x + layout->w) - layout->r.x;
    layout->r.h = (int)lround(layout->y + layout->h) - layout->r.y;
}

void layoutInlineBox(LayoutNode *node)
{
    layoutBlock(node, 0, 0, 1);
    setPixels(&node->layout);
}

void moveLayout(LayoutNode *node, double byX, double byY)
{
    node->layout.x += byX;
    node->layout.y += byY;
    setPixels(&node->layout);
    for (LineNode *line = node->lines; line; line = line->next)
    {
        line->baseline += byY;
        for (PositionedWord *item = line->text; item; item = item->next)
        {
            item->layout.x += byX;
            item->layout.y += byY;
        }
    }
    for (LayoutNode *child = node->child; child; child = child->next)
        moveLayout(child, byX, byY);
}

/* text-align is set on the element around the run. */
static void applyTextAlign(LayoutNode *run)
{
    double alignment = run->parent->tag->style.textalign.value;
    if (alignment <= 0)
        return;

    double factor = alignment >= 2 ? 1.0 : 0.5;
    for (LineNode *line = run->lines; line; line = line->next)
    {
        double offset = (run->layout.w - line->width) * factor;
        if (offset <= 0)
            continue;
        for (PositionedWord *item = line->text; item; item = item->next)
        {
            item->layout.x += offset;
            if (item->node->type == LAYOUT_BOX)
                moveLayout(item->node, offset, 0);
        }
    }
}

static void layoutRun(LayoutNode *run, double x, double y, int fitContent)
{
    run->layout.x = x;
    run->layout.y = y;
    run->layout.w = containingWidth(run);
    double widest = IFCLayout(run, fitContent ? INFINITY : run->layout.w);
    if (fitContent)
        run->layout.w = widest;
    applyTextAlign(run);
}

void BFCLayout(LayoutNode *root, double x, double y, double *w, double *h, int fitContent, int onlyOne)
{
    if (!root)
        return;

    LayoutNode *node = root;
    double offY = y;
    // The open bottom margin of whichever in-flow sibling came before this
    // one, not yet applied to offY: adjacent vertical margins collapse to
    // the larger of the two instead of stacking, so the actual gap is
    // resolved (max, not sum) only once the next sibling's own margin-top
    // is known.
    double pendingMarginBottom = 0;

    while (node)
    {
        if (node->type == LAYOUT_BOX)
        {
            double marginTop = BOXPX(node, margintop);
            double collapsedTop = marginTop > pendingMarginBottom ? marginTop : pendingMarginBottom;

            layoutBlock(node, x, offY + collapsedTop, fitContent);

            offY = node->layout.y + node->layout.h;
            pendingMarginBottom = BOXPX(node, marginbottom);

            double outerWidth = node->layout.w + BOXPX(node, marginleft) + BOXPX(node, marginright);
            if (outerWidth > *w)
            {
                *w = outerWidth;
            }
        }
        else
        {
            layoutRun(node, x, offY + pendingMarginBottom, fitContent);
            pendingMarginBottom = 0;

            if (node->layout.w > *w)
            {
                *w = node->layout.w;
            }

            offY = node->layout.y + node->layout.h;
        }

        setPixels(&node->layout);

        if (onlyOne)
        {
            break;
        }
        node = node->next;
    }

    *h = (offY + pendingMarginBottom) - y;
}
