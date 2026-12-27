#include "HTML/formatting.h"
#include "HTML/dom_node.h"

static double outerWidth(const LayoutNode *item)
{
    return item->layout.w + BOXPX(item, marginleft) + BOXPX(item, marginright);
}

static double outerHeight(const LayoutNode *item)
{
    return item->layout.h + BOXPX(item, margintop) + BOXPX(item, marginbottom);
}

/* What to write as item's width or height so that its whole box comes to size. */
static CSSLength sizeForBox(const LayoutNode *item, double size, double padding)
{
    if (!item->tag->style.borderBox)
        size -= padding;
    return makeCSSLength(size > 0 ? size : 0, CSS_PX);
}

static double layoutFlexRow(LayoutNode *root, int intrinsicWidth)
{
    double totalWidth = 0.0;
    int autoWidths = 0;
    for (LayoutNode *item = root->child; item; item = item->next)
    {
        if (!item->tag)
            continue;
        double width = 0, height = 0;
        BFCLayout(item, item->layout.x, item->layout.y, &width, &height, 1, 1);
        totalWidth += outerWidth(item);
        if (!boxHasOwnWidth(item))
            autoWidths++;
        if (item->next)
            totalWidth += BOXPX(root, columnGap);
    }

    // During fit-content measurement the parent is still waiting for our width.
    if (intrinsicWidth)
        root->layout.w = boxClampWidth(root, totalWidth + BOXPX(root, paddingleft) + BOXPX(root, paddingright));

    double availWidth = boxContentWidth(root);
    double scale = totalWidth > availWidth ? availWidth / totalWidth : 1.0;

    double offX = root->layout.x + BOXPX(root, paddingleft);
    double offY = root->layout.y + BOXPX(root, paddingtop);
    double maxChildH = 0;
    for (LayoutNode *item = root->child; item; item = item->next)
    {
        if (!item->tag)
            continue;
        CSSLength originalWidth = item->tag->style.width;
        if (scale < 1.0 || !boxHasOwnWidth(item))
        {
            double itemWidth = item->layout.w * scale;
            if (scale == 1.0 && autoWidths > 0)
                itemWidth += (availWidth - totalWidth) / autoWidths;
            item->tag->style.width = sizeForBox(item, itemWidth, BOXPX(item, paddingleft) + BOXPX(item, paddingright));
        }
        double width = 0, height = 0;
        BFCLayout(item, offX, offY, &width, &height, 0, 1);
        item->tag->style.width = originalWidth;
        if (outerHeight(item) > maxChildH)
            maxChildH = outerHeight(item);
        offX += outerWidth(item);
        if (item->next)
            offX += BOXPX(root, columnGap);
    }
    return maxChildH;
}

static double layoutFlexColumn(LayoutNode *root, int intrinsicWidth)
{
    double totalHeight = 0.0, maxChildW = 0;
    for (LayoutNode *item = root->child; item; item = item->next)
    {
        if (!item->tag)
            continue;
        double width = 0, height = 0;
        BFCLayout(item, item->layout.x, item->layout.y, &width, &height, intrinsicWidth, 1);
        totalHeight += outerHeight(item);
        if (outerWidth(item) > maxChildW)
            maxChildW = outerWidth(item);
        if (item->next)
            totalHeight += BOXPX(root, rowGap);
    }
    if (intrinsicWidth)
        root->layout.w = boxClampWidth(root, maxChildW + BOXPX(root, paddingleft) + BOXPX(root, paddingright));

    double availHeight = 0, scale = 1.0;
    if (boxHeight(root, &availHeight))
    {
        availHeight -= BOXPX(root, paddingtop) + BOXPX(root, paddingbottom);
        if (totalHeight > availHeight)
            scale = availHeight / totalHeight;
    }

    double offX = root->layout.x + BOXPX(root, paddingleft);
    double top = root->layout.y + BOXPX(root, paddingtop);
    double offY = top;
    for (LayoutNode *item = root->child; item; item = item->next)
    {
        if (!item->tag)
            continue;
        CSSLength originalHeight = item->tag->style.height;
        if (scale < 1.0)
            item->tag->style.height = sizeForBox(item, item->layout.h * scale, BOXPX(item, paddingtop) + BOXPX(item, paddingbottom));
        double width = 0, height = 0;
        BFCLayout(item, offX, offY, &width, &height, 0, 1);
        item->tag->style.height = originalHeight;
        offY += outerHeight(item);
        if (item->next)
            offY += BOXPX(root, rowGap);
    }
    return offY - top;
}

double FlexLayout(LayoutNode *root, int fitContent)
{
    return root->tag->style.flexDirection ? layoutFlexColumn(root, fitContent)
                                          : layoutFlexRow(root, fitContent);
}
