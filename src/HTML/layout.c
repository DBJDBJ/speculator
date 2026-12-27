#include "HTML/formatting.h"
#include "HTML/dom_node.h"
#include "renderer/renderer.h"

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
    /* tag->parent->layout.w/.h (percentage-resolution basis against a parent's
       actual box) was never wired up even in the old TagNode-based code -- nothing
       ever wrote a TagNode's own .layout, only LayoutNode's -- so "height"/implicit
       width here were always just WINDOW_H/WINDOW_W in practice already; dom_node
       carries no .layout at all, matching that reality rather than reviving it. */
    double basis = WINDOW_W;
    if (!strcmp(property, "height") || !strcmp(property, "maxHeight"))
        basis = WINDOW_H;
    else if (!strcmp(property, "fontsize"))
        basis = parentFontSize;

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

// borderBoxY is this box's final border-box top: the caller has already
// resolved margin collapsing with whatever came before, so this box's own
// margin-top is not added again here.
static void layoutBlock(LayoutNode *node, int x, int borderBoxY, int fitContent)
{
    node->layout.x = x + CSSPX(node->tag, marginleft);
    node->layout.y = borderBoxY;

    double width = 0, height = 0;

    int ownFit = node->tag->style.fitContent;

    if (node->tag->style.displayInner == DISPLAY_INNER_FLEX)
    {
        FlexLayout(node, node->layout.x, node->layout.y, &width, &height, fitContent || ownFit);
    }
    else
    {
        if (CSS_NUMERIC(node->tag, width) && !ownFit)
        {
            node->layout.w = CSSPX(node->tag, paddingleft) + CSSPX(node->tag, width) + CSSPX(node->tag, paddingright);
            BFCLayout(node->child, node->layout.x + CSSPX(node->tag, paddingleft), node->layout.y + CSSPX(node->tag, paddingtop), &width, &height, 0, 0);
        }
        else if (fitContent || ownFit)
        {
            BFCLayout(node->child, node->layout.x + CSSPX(node->tag, paddingleft), node->layout.y + CSSPX(node->tag, paddingtop), &width, &height, 1, 0);
            node->layout.w = CSSPX(node->tag, paddingleft) + width + CSSPX(node->tag, paddingright);
        }
        else
        {
            if (node->parent)
            {
                double avail = node->parent->layout.w - CSSPX(node->parent->tag, paddingleft) - CSSPX(node->parent->tag, paddingright) - CSSPX(node->tag, marginleft) - CSSPX(node->tag, marginright);
                node->layout.w = avail;
            }
            else
                node->layout.w = WINDOW_W;

            BFCLayout(node->child, node->layout.x + CSSPX(node->tag, paddingleft), node->layout.y + CSSPX(node->tag, paddingtop), &width, &height, 0, 0);
        }

        if (CSS_NUMERIC(node->tag, height) && !ownFit)
        {
            node->layout.h = CSSPX(node->tag, paddingtop) + CSSPX(node->tag, height) + CSSPX(node->tag, paddingbottom);
        }
        else
        {
            node->layout.h = CSSPX(node->tag, paddingtop) + height + CSSPX(node->tag, paddingbottom);
        }
    }
}

// text-align only ever reaches an IFC box through the real block ancestor
// that owns it (node->parent), since the box itself is an anonymous
// wrapper with no TagNode/style of its own.
static void applyTextAlign(LayoutNode *node)
{
    if (!node->parent || !node->parent->tag)
        return;

    double alignment = node->parent->tag->style.textalign.value;
    if (alignment <= 0)
        return;

    double factor = alignment >= 2 ? 1.0 : 0.5;
    for (LineNode *line = node->lines; line; line = line->next)
    {
        double offset = (node->layout.w - line->width) * factor;
        if (offset <= 0)
            continue;
        for (PositionedWord *word = line->text; word; word = word->next)
            word->layout.x += offset;
    }
}

static void layoutInlineBlock(LayoutNode *node, int x, int y, int fitContent)
{
    node->layout.h = 0;
    clearLayoutLines(node);
    node->layout.x = x;
    node->layout.y = y;

    if (!fitContent)
    {
        if (node->parent)
            node->layout.w = node->parent->layout.w - CSSPX(node->parent->tag, paddingleft) - CSSPX(node->parent->tag, paddingright);
        else
            node->layout.w = WINDOW_W;

        double wdth = 0, hgth = 0;

        IFCLayout(node->child, node, node->layout.x, node->layout.y, &wdth, &hgth, fitContent);
        applyTextAlign(node);
    }
    else
    {
        double wdth = 0, hgth = 0;

        IFCLayout(node->child, node, node->layout.x, node->layout.y, &wdth, &hgth, fitContent);

        node->layout.w = wdth;
        applyTextAlign(node);
    }
}

void BFCLayout(LayoutNode *root, double x, double y, double *w, double *h, int fitContent, int onlyOne)
{
    if (!root)
        return;

    LayoutNode *node = root;
    int offX = x;
    int offY = y;
    // The open bottom margin of whichever in-flow sibling came before this
    // one, not yet applied to offY: adjacent vertical margins collapse to
    // the larger of the two instead of stacking, so the actual gap is
    // resolved (max, not sum) only once the next sibling's own margin-top
    // is known.
    int pendingMarginBottom = 0;

    while (node)
    {
        if (node->type != 2 && node->tag)
        {
            int marginTop = CSSPX(node->tag, margintop);
            int collapsedTop = marginTop > pendingMarginBottom ? marginTop : pendingMarginBottom;

            layoutBlock(node, offX, offY + collapsedTop, fitContent);

            offY = node->layout.y + node->layout.h;
            pendingMarginBottom = CSSPX(node->tag, marginbottom);

            if (node->tag->element.html.enum_ == HTML_ELEMENT_BR)
            {
                offY += 10;
            }

            if (node->layout.w > *w)
            {
                *w = node->layout.w;
            }
        }
        else
        {
            layoutInlineBlock(node, offX, offY + pendingMarginBottom, fitContent);
            pendingMarginBottom = 0;

            if (node->layout.w > *w)
            {
                *w = node->layout.w;
            }

            offY = node->layout.y + node->layout.h;
        }

        node->layout.r.x = node->layout.x;
        node->layout.r.y = node->layout.y;
        node->layout.r.w = node->layout.w;
        node->layout.r.h = node->layout.h;

        if (onlyOne)
        {
            break;
        }
        node = node->next;
    }

    *h = (offY + pendingMarginBottom) - y;
}
