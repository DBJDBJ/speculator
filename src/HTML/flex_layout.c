#include "HTML/formatting.h"
#include "HTML/dom_node.h"

#include <math.h>

/* The children of a flex box are its items: boxes, and runs of text that stand directly in
   it. A run has no style of its own, so it counts as having the initial values. */

double horizontalMargins(const LayoutNode *item)
{
    return item->tag ? BOXPX(item, marginleft) + BOXPX(item, marginright) : 0;
}

double verticalMargins(const LayoutNode *item)
{
    return item->tag ? BOXPX(item, margintop) + BOXPX(item, marginbottom) : 0;
}

static double grow(const LayoutNode *item)   { return item->tag ? item->tag->style.flexGrow : 0; }
static double shrink(const LayoutNode *item) { return item->tag ? item->tag->style.flexShrink : 1; }

static bool isAuto(const LayoutNode *item, CSSLength length)
{
    return item->tag && cssLengthIsAuto(length);
}

/* The first item of the next line, or nullptr. */
static LayoutNode *lineEnd(LayoutNode *item)
{
    do
        item = item->next;
    while (item && !item->startsLine);
    return item;
}

/* What to write as an item's width or height so that its whole box comes to size. */
static CSSLength sizeForBox(const LayoutNode *item, double size, double insets)
{
    if (!item->tag->style.borderBox)
        size -= insets;
    return makeCSSLength(size > 0 ? size : 0, CSS_PX);
}

/* Lays out item at 0, 0; moveItem() puts it in place. INFINITY for width makes it as wide
   as its content or its own style asks for, NAN for height as tall. */
static void layoutItem(LayoutNode *item, double width, double height)
{
    if (!item->tag)
    {
        layoutRun(item, 0, 0, width);
        return;
    }

    Styles *style = &item->tag->style;
    Styles saved = *style;
    if (isfinite(width))
    {
        style->width = sizeForBox(item, width, boxInset(item, SIDE_LEFT) + boxInset(item, SIDE_RIGHT));
        style->fitContent = 0;
    }
    if (isfinite(height))
        style->height = sizeForBox(item, height, boxInset(item, SIDE_TOP) + boxInset(item, SIDE_BOTTOM));

    double ignoredWidth = 0, ignoredHeight = 0;
    BFCLayout(item, 0, 0, &ignoredWidth, &ignoredHeight, isinf(width), 1);
    *style = saved;
}

/* Sets item's layout.w to the width it has when nothing limits its content. Every flex box
   around an item asks for this, so the answer is kept: without that, each level of nesting
   would double the work. Only an item's own percentages depend on the box around it. */
void measureWidth(LayoutNode *item, double available)
{
    const Styles *style = item->tag ? &item->tag->style : nullptr;
    bool depends = style && (hasPercent(style->width) || hasPercent(style->maxWidth) ||
                             hasPercent(style->paddingleft) || hasPercent(style->paddingright));
    if (!item->measured || (depends && item->measuredIn != available))
    {
        layoutItem(item, INFINITY, NAN);
        item->measured = true;
        item->measuredIn = available;
        item->measuredWidth = item->layout.w;
    }
    item->layout.w = item->measuredWidth;
}

/* Sets item's layout.w and .h for this width and no height asked for. If the answer is
   known already, what is in the item is left for finishItem(): it may well be laid out for
   another height first. This too keeps nested flex boxes from doubling the work. */
void settleItem(LayoutNode *item, double width)
{
    const Styles *style = item->tag ? &item->tag->style : nullptr;
    bool depends = style && (hasPercent(style->height) || hasPercent(style->maxWidth) ||
                             hasPercent(style->paddingleft) || hasPercent(style->paddingright) ||
                             hasPercent(style->paddingtop) || hasPercent(style->paddingbottom));
    item->outdated = item->settled && !depends && item->settledWidth == width;
    if (item->outdated)
    {
        item->layout.w = item->tag ? boxClampWidth(item, width) : width;
        item->layout.h = item->settledHeight;
        return;
    }
    layoutItem(item, width, NAN);
    item->settled = true;
    item->settledWidth = width;
    item->settledHeight = item->layout.h;
}

void finishItem(LayoutNode *item)
{
    if (item->outdated)
        layoutItem(item, item->settledWidth, NAN);
    item->outdated = false;
}

void stretchItem(LayoutNode *item, double height)
{
    /* only these place their content by their own height */
    DisplayInner inner = item->tag->style.displayInner;
    if (inner == DISPLAY_INNER_FLEX || inner == DISPLAY_INNER_GRID || height < item->layout.h)
    {
        layoutItem(item, item->layout.w, height);
        item->outdated = false;
        return;
    }
    finishItem(item);
    setBoxHeight(item, height);
}

void moveItem(LayoutNode *item, double x, double y)
{
    if (item->tag)
    {
        x += BOXPX(item, marginleft);
        y += BOXPX(item, margintop);
    }
    moveLayout(item, x - item->layout.x, y - item->layout.y);
}

/* flex-basis, as the size of the whole box. False when the content decides. */
static bool basisSize(const LayoutNode *item, double available, double insets, double *size)
{
    if (!item->tag || !cssLengthHasNumericValue(item->tag->style.flexBasis))
        return false;
    CSSLength basis = item->tag->style.flexBasis;
    *size = basis.unit == CSS_PERCENT ? available * basis.value / 100 : boxLengthPx(item, basis);
    *size = item->tag->style.borderBox ? fmax(*size, insets) : *size + insets;
    return true;
}

/* An item's width before spare space is shared out. It has been measured already. */
static double baseWidth(const LayoutNode *item, double available)
{
    double size;
    if (basisSize(item, available, item->tag ? boxInset(item, SIDE_LEFT) + boxInset(item, SIDE_RIGHT) : 0, &size))
        return boxClampWidth(item, size);
    return item->layout.w;
}

/* A floor under flex-shrink, so a row of items wider than it has room for settles into
   each one narrower rather than crushing some toward zero width. measureWidth() has
   already measured every item with nothing constraining it, which is exactly right
   as a floor for content that cannot itself get narrower -- an explicit width, an
   image, anything replaced: that measurement already reflects the most it can be
   squeezed, since nothing in it will shrink to begin with. For wrappable text it is
   conservative (that measurement is its full unwrapped width, wider than the
   narrowest word-by-word wrap the real CSS automatic minimum size allows), which
   only means such text does not shrink as far as it correctly could -- never that it
   is crushed, the bug this exists to stop. The narrower, spec-exact figure needs a
   dedicated min-content pass through the layout tree, deferred to the C23 refactor. */
static double shrinkFloor(const LayoutNode *item)
{
    return item->tag ? item->measuredWidth : 0;
}

/* The same for its height, which is never less than its content takes. */
static double baseHeight(const LayoutNode *root, const LayoutNode *item)
{
    double available, size;
    bool known = boxHeight(root, &available);
    if (!item->tag || (item->tag->style.flexBasis.unit == CSS_PERCENT && !known))
        return item->layout.h;
    available = known ? available - boxInset(root, SIDE_TOP) - boxInset(root, SIDE_BOTTOM) : 0;
    if (!basisSize(item, available, boxInset(item, SIDE_TOP) + boxInset(item, SIDE_BOTTOM), &size))
        return item->layout.h;
    return isAuto(item, item->tag->style.height) ? fmax(size, item->layout.h) : size;
}

/* What an item of this size becomes when spare space, or a shortage below 0, is shared. */
static double flexedSize(const LayoutNode *item, double size, double spare, double grows, double shrinks)
{
    if (spare > 0 && grows > 0)
        return size + spare * grow(item) / fmax(grows, 1);
    if (spare < 0 && shrinks > 0)
        return fmax(0, size + spare * shrink(item) * size / shrinks);
    return size;
}

double justifyStart(JustifyContent justify, double spare, int items, double *between)
{
    *between = 0;
    switch (justify)
    {
    case JUSTIFY_START:
        return 0;
    case JUSTIFY_CENTER:
        return spare / 2;
    case JUSTIFY_END:
        return spare;
    case JUSTIFY_SPACE_BETWEEN:
        if (spare > 0 && items > 1)
            *between = spare / (items - 1);
        return 0;
    case JUSTIFY_SPACE_AROUND:
        if (spare > 0)
            *between = spare / items;
        return *between / 2;
    case JUSTIFY_SPACE_EVENLY:
        if (spare > 0)
            *between = spare / (items + 1);
        return *between;
    }
    return 0;
}

double alignOffset(AlignItems align, double spare, bool autoBefore, bool autoAfter)
{
    if (autoBefore || autoAfter)
        return spare <= 0 || !autoBefore ? 0 : autoAfter ? spare / 2 : spare;
    switch (align)
    {
    case ALIGN_AUTO:
    case ALIGN_STRETCH:
    case ALIGN_START:
        return 0;
    case ALIGN_CENTER:
        return spare / 2;
    case ALIGN_END:
        return spare;
    }
    return 0;
}

/* Gives the items from first up to end their final widths. */
static void flexLine(LayoutNode *first, const LayoutNode *end, double available, double gap)
{
    double used = -gap, grows = 0, shrinks = 0;
    for (const LayoutNode *item = first; item != end; item = item->next)
    {
        double width = baseWidth(item, available);
        used += gap + width + horizontalMargins(item);
        grows += grow(item);
        shrinks += shrink(item) * width;
    }
    for (LayoutNode *item = first; item != end; item = item->next)
    {
        double size = flexedSize(item, baseWidth(item, available), available - used, grows, shrinks);
        settleItem(item, fmax(size, shrinkFloor(item)));
    }
}

/* Places the items from first up to end side by side. They share a line this tall. */
static void placeLine(const LayoutNode *root, LayoutNode *first, const LayoutNode *end, double y, double height)
{
    double gap = BOXPX(root, columnGap), used = -gap, between;
    int items = 0, autos = 0;
    for (const LayoutNode *item = first; item != end; item = item->next)
    {
        used += gap + item->layout.w + horizontalMargins(item);
        items++;
        if (item->tag)
            autos += cssLengthIsAuto(item->tag->style.marginleft) + cssLengthIsAuto(item->tag->style.marginright);
    }
    double spare = boxContentWidth(root) - used;
    double autoMargin = autos && spare > 0 ? spare / autos : 0;
    double x = root->layout.x + boxInset(root, SIDE_LEFT) +
               justifyStart(root->tag->style.justifyContent, autoMargin > 0 ? 0 : spare, items, &between);

    for (LayoutNode *item = first; item != end; item = item->next)
    {
        const Styles *style = item->tag ? &item->tag->style : nullptr;
        bool autoTop = style && cssLengthIsAuto(style->margintop);
        bool autoBottom = style && cssLengthIsAuto(style->marginbottom);
        double least = height - verticalMargins(item);
        if (style && root->tag->style.alignItems == ALIGN_STRETCH && cssLengthIsAuto(style->height) &&
            !autoTop && !autoBottom && least > item->layout.h)
            stretchItem(item, least);
        finishItem(item);

        if (style && cssLengthIsAuto(style->marginleft))
            x += autoMargin;
        double spareHeight = height - item->layout.h - verticalMargins(item);
        moveItem(item, x, y + alignOffset(root->tag->style.alignItems, spareHeight, autoTop, autoBottom));
        x += item->layout.w + horizontalMargins(item) + gap + between;
        if (style && cssLengthIsAuto(style->marginright))
            x += autoMargin;
    }
}

static double lineHeight(const LayoutNode *first, const LayoutNode *end)
{
    double height = 0;
    for (const LayoutNode *item = first; item != end; item = item->next)
        height = fmax(height, item->layout.h + verticalMargins(item));
    return height;
}

static double layoutFlexRow(LayoutNode *root, int intrinsicWidth)
{
    double gap = BOXPX(root, columnGap), total = -gap;
    for (LayoutNode *item = root->child; item; item = item->next)
    {
        measureWidth(item, boxContentWidth(root));
        total += gap + item->layout.w + horizontalMargins(item);
    }
    if (!root->child)
        total = 0;
    // During fit-content measurement the parent is still waiting for our width.
    if (intrinsicWidth)
        root->layout.w = boxClampWidth(root, total + boxInset(root, SIDE_LEFT) + boxInset(root, SIDE_RIGHT));

    double available = boxContentWidth(root), used = 0;
    int lines = 0;
    for (LayoutNode *item = root->child; item; item = item->next)
    {
        double width = baseWidth(item, available) + horizontalMargins(item);
        item->startsLine = !lines || (root->tag->style.flexWrap && used + gap + width > available + 0.01);
        used = item->startsLine ? width : used + gap + width;
        lines += item->startsLine;
    }

    double rowGap = BOXPX(root, rowGap), height = lines ? rowGap * (lines - 1) : 0;
    for (LayoutNode *first = root->child, *end; first; first = end)
    {
        end = lineEnd(first);
        flexLine(first, end, available, gap);
        height += lineHeight(first, end);
    }

    /* A flex box taller than its lines makes each of them taller. */
    double extra = lines ? fmax(0, boxContentHeight(root, height) - height) / lines : 0;
    double y = root->layout.y + boxInset(root, SIDE_TOP);
    for (LayoutNode *first = root->child, *end; first; first = end)
    {
        end = lineEnd(first);
        double tall = lineHeight(first, end) + extra;
        placeLine(root, first, end, y, tall);
        y += tall + rowGap;
    }
    return height;
}

static double layoutFlexColumn(LayoutNode *root, int intrinsicWidth)
{
    double insets = boxInset(root, SIDE_LEFT) + boxInset(root, SIDE_RIGHT);
    if (intrinsicWidth)
    {
        double widest = 0;
        for (LayoutNode *item = root->child; item; item = item->next)
        {
            measureWidth(item, boxContentWidth(root));
            widest = fmax(widest, item->layout.w + horizontalMargins(item));
        }
        root->layout.w = boxClampWidth(root, widest + insets);
    }

    AlignItems align = root->tag->style.alignItems;
    double available = boxContentWidth(root), gap = BOXPX(root, rowGap);
    double height = -gap, grows = 0, shrinks = 0;
    int items = 0, autos = 0;
    for (LayoutNode *item = root->child; item; item = item->next)
    {
        const Styles *style = item->tag ? &item->tag->style : nullptr;
        double room = available - horizontalMargins(item);
        bool ownWidth = style && (boxHasOwnWidth(item) || style->fitContent);
        bool stretched = align == ALIGN_STRETCH && !ownWidth &&
                         !(style && (cssLengthIsAuto(style->marginleft) || cssLengthIsAuto(style->marginright)));
        measureWidth(item, available);
        settleItem(item, stretched || (!ownWidth && item->layout.w > room) ? room : item->layout.w);

        double size = baseHeight(root, item);
        height += gap + size + verticalMargins(item);
        grows += grow(item);
        /* content does not shrink; only a height the style asks for does */
        shrinks += isAuto(item, style ? style->height : (CSSLength){}) || !style ? 0 : shrink(item) * size;
        items++;
        if (style)
            autos += cssLengthIsAuto(style->margintop) + cssLengthIsAuto(style->marginbottom);
    }
    if (!items)
        return 0;

    double spare = boxContentHeight(root, height) - height, used = -gap;
    for (LayoutNode *item = root->child; item; item = item->next)
    {
        double size = baseHeight(root, item);
        bool rigid = spare < 0 && (!item->tag || cssLengthIsAuto(item->tag->style.height));
        double flexed = rigid ? size : flexedSize(item, size, spare, grows, shrinks);
        if (item->tag && fabs(flexed - item->layout.h) > 0.01)
        {
            layoutItem(item, item->layout.w, flexed);
            item->outdated = false;
        }
        finishItem(item);
        used += gap + item->layout.h + verticalMargins(item);
    }

    double between;
    spare = boxContentHeight(root, height) - used;
    double autoMargin = autos && spare > 0 ? spare / autos : 0;
    double y = root->layout.y + boxInset(root, SIDE_TOP) +
               justifyStart(root->tag->style.justifyContent, autoMargin > 0 ? 0 : spare, items, &between);
    for (LayoutNode *item = root->child; item; item = item->next)
    {
        const Styles *style = item->tag ? &item->tag->style : nullptr;
        if (style && cssLengthIsAuto(style->margintop))
            y += autoMargin;
        double offset = alignOffset(align, available - item->layout.w - horizontalMargins(item),
                                    style && cssLengthIsAuto(style->marginleft),
                                    style && cssLengthIsAuto(style->marginright));
        moveItem(item, root->layout.x + boxInset(root, SIDE_LEFT) + offset, y);
        y += item->layout.h + verticalMargins(item) + gap + between;
        if (style && cssLengthIsAuto(style->marginbottom))
            y += autoMargin;
    }
    return height;
}

double FlexLayout(LayoutNode *root, int fitContent)
{
    return root->tag->style.flexDirection ? layoutFlexColumn(root, fitContent)
                                          : layoutFlexRow(root, fitContent);
}
