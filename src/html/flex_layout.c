#include "html/formatting.h"
#include "html/dom_node.h"

#include <math.h>

/* The children of a flex box are its items: boxes, and runs of text that stand directly in
   it. A run has no style of its own, so it counts as having the initial values. */

double horizontal_margins(const layout_node *item)
{
    return item->topology.tag ? BOXPX(item, marginleft) + BOXPX(item, marginright) : 0;
}

double vertical_margins(const layout_node *item)
{
    return item->topology.tag ? BOXPX(item, margintop) + BOXPX(item, marginbottom) : 0;
}

static double grow(const layout_node *item)   { return item->topology.tag ? item->topology.tag->style.flexGrow : 0; }
static double shrink(const layout_node *item) { return item->topology.tag ? item->topology.tag->style.flexShrink : 1; }

[[nodiscard]] static bool is_auto(const layout_node *item, css_length length)
{
    return item->topology.tag && css_length_is_auto(length);
}

/* The first item of the next line, or nullptr. */
[[nodiscard]] static layout_node *line_end(layout_node *item)
{
    do
        item = item->topology.next;
    while (item && !item->geometry.startsLine);
    return item;
}

/* What to write as an item's width or height so that its whole box comes to size. */
[[nodiscard]] static css_length size_for_box(const layout_node *item, double size, double insets)
{
    if (!item->topology.tag->style.borderBox)
        size -= insets;
    return make_css_length(size > 0 ? size : 0, CSS_PX);
}

/* Lays out item at 0, 0; move_item() puts it in place. INFINITY for width makes it as wide
   as its content or its own style asks for, NAN for height as tall. */
static void layout_item(layout_node *item, double width, double height)
{
    if (!item->topology.tag)
    {
        layout_run(item, 0, 0, width);
        return;
    }

    css_styles *style = &item->topology.tag->style;
    css_styles saved = *style;
    if (isfinite(width))
    {
        style->width = size_for_box(item, width, box_inset(item, SIDE_LEFT) + box_inset(item, SIDE_RIGHT));
        style->fitContent = 0;
    }
    if (isfinite(height))
        style->height = size_for_box(item, height, box_inset(item, SIDE_TOP) + box_inset(item, SIDE_BOTTOM));

    double ignoredWidth = 0, ignoredHeight = 0;
    bfc_layout(item, 0, 0, &ignoredWidth, &ignoredHeight, isinf(width), true);
    *style = saved;
}

/* Sets item's layout.w to the width it has when nothing limits its content. Every flex box
   around an item asks for this, so the answer is kept: without that, each level of nesting
   would double the work. Only an item's own percentages depend on the box around it. */
void measure_width(layout_node *item, double available)
{
    const css_styles *style = item->topology.tag ? &item->topology.tag->style : nullptr;
    bool depends = style && (has_percent(style->width) || has_percent(style->maxWidth) ||
                             has_percent(style->paddingleft) || has_percent(style->paddingright));
    if (!item->geometry.measured || (depends && item->geometry.measuredIn != available))
    {
        layout_item(item, INFINITY, NAN);
        item->geometry.measured = true;
        item->geometry.measuredIn = available;
        item->geometry.measuredWidth = item->geometry.rect.w;
    }
    item->geometry.rect.w = item->geometry.measuredWidth;
}

/* Sets item's layout.w and .h for this width and no height asked for. If the answer is
   known already, what is in the item is left for finish_item(): it may well be laid out for
   another height first. This too keeps nested flex boxes from doubling the work. */
void settle_item(layout_node *item, double width)
{
    const css_styles *style = item->topology.tag ? &item->topology.tag->style : nullptr;
    bool depends = style && (has_percent(style->height) || has_percent(style->maxWidth) ||
                             has_percent(style->paddingleft) || has_percent(style->paddingright) ||
                             has_percent(style->paddingtop) || has_percent(style->paddingbottom));
    item->geometry.outdated = item->geometry.settled && !depends && item->geometry.settledWidth == width;
    if (item->geometry.outdated)
    {
        item->geometry.rect.w = item->topology.tag ? box_clamp_width(item, width) : width;
        item->geometry.rect.h = item->geometry.settledHeight;
        return;
    }
    layout_item(item, width, NAN);
    item->geometry.settled = true;
    item->geometry.settledWidth = width;
    item->geometry.settledHeight = item->geometry.rect.h;
}

void finish_item(layout_node *item)
{
    if (item->geometry.outdated)
        layout_item(item, item->geometry.settledWidth, NAN);
    item->geometry.outdated = false;
}

void stretch_item(layout_node *item, double height)
{
    /* only these place their content by their own height */
    display_inner inner = item->topology.tag->style.displayInner;
    if (inner == DISPLAY_INNER_FLEX || inner == DISPLAY_INNER_GRID || height < item->geometry.rect.h)
    {
        layout_item(item, item->geometry.rect.w, height);
        item->geometry.outdated = false;
        return;
    }
    finish_item(item);
    set_box_height(item, height);
}

void move_item(layout_node *item, double x, double y)
{
    if (item->topology.tag)
    {
        x += BOXPX(item, marginleft);
        y += BOXPX(item, margintop);
    }
    move_layout(item, x - item->geometry.rect.x, y - item->geometry.rect.y);
}

/* flex-basis, as the size of the whole box. False when the content decides. */
[[nodiscard]] static bool basis_size(const layout_node *item, double available, double insets, double *size)
{
    if (!item->topology.tag || !css_length_has_numeric_value(item->topology.tag->style.flexBasis))
        return false;
    css_length basis = item->topology.tag->style.flexBasis;
    *size = basis.unit == CSS_PERCENT ? available * basis.value / 100 : box_length_px(item, basis);
    *size = item->topology.tag->style.borderBox ? fmax(*size, insets) : *size + insets;
    return true;
}

/* An item's width before spare space is shared out. It has been measured already. */
[[nodiscard]] static double base_width(const layout_node *item, double available)
{
    double size;
    if (basis_size(item, available, item->topology.tag ? box_inset(item, SIDE_LEFT) + box_inset(item, SIDE_RIGHT) : 0, &size))
        return box_clamp_width(item, size);
    return item->geometry.rect.w;
}

/* How wide item's own content needs to be, at minimum -- never an override, only what is
   really in there, so this is safe to call on any descendant while measuring an ancestor.
   A percentage width, or a percentage max-width (an <img style="max-width:100%"> with no
   width of its own, 14 of them here), cannot itself set a floor -- but only for a box with
   a natural/intrinsic size (an image, most of all): a percentage on an ordinary box is not
   a size at all without a resolved container width, so it counts as not set there and the
   content underneath still decides, or every Bootstrap column at max-width: 33% would
   report 0 and the box around it could be crushed. Next, includeOwnWidth lets a box with
   its own width or a natural/intrinsic size floor at that width -- on, except for the one
   top-level call shrink_floor() makes on the flex item itself, where the item's own width
   must not override its content (see shrink_floor()'s own comment); every other call,
   including every descendant reached while measuring an ancestor, leaves it on. Next, a
   nowrap flex row cannot get narrower than its items end to end, plus the gap between
   them and its own border and padding; flex-direction: column does not collapse this way
   -- wrapping to a new row is what a column's items cannot do, so a column floors at its
   widest child like anything else below. Everything else -- an ordinary block, a
   wrapping or column flex box, a run -- is as narrow as its widest child plus that
   child's own margins, plus its own border and padding; for a LAYOUT_TEXT node that
   "child" search bottoms out at its widest word, already measured, no font needed. */
[[nodiscard]] static double content_min_content_width(layout_node *item);

[[nodiscard]] static double content_min_content_width_core(layout_node *item, bool includeOwnWidth)
{
    double width;
    if (item->topology.type == LAYOUT_TEXT)
    {
        width = 0;
        for (const text_word *word = item->topology.tag->text.rendered; word; word = word->next)
            width = fmax(width, (double)word->width);
    }
    else
    {
        bool ownsBox = item->topology.tag != nullptr;
        bool floorsAtZero = ownsBox && box_has_natural_size(item) &&
                            (has_percent(item->topology.tag->style.width) ||
                             (css_length_is_auto(item->topology.tag->style.width) &&
                              has_percent(item->topology.tag->style.maxWidth)));
        double own;
        bool isRow = ownsBox && item->topology.tag->style.displayInner == DISPLAY_INNER_FLEX &&
                     !item->topology.tag->style.flexWrap && !item->topology.tag->style.flexDirection;

        if (floorsAtZero)
            width = 0;
        else if (includeOwnWidth && ownsBox && box_own_or_natural_width(item, &own))
            width = own;
        else if (isRow)
        {
            width = 0;
            int count = 0;
            for (layout_node *child = item->topology.child; child; child = child->topology.next, count++)
                width += content_min_content_width(child) + horizontal_margins(child);
            if (count > 1)
                width += BOXPX(item, columnGap) * (count - 1);
            width += box_inset(item, SIDE_LEFT) + box_inset(item, SIDE_RIGHT);
        }
        else
        {
            width = 0;
            for (layout_node *child = item->topology.child; child; child = child->topology.next)
                width = fmax(width, content_min_content_width(child) + horizontal_margins(child));
            if (ownsBox)
                width += box_inset(item, SIDE_LEFT) + box_inset(item, SIDE_RIGHT);
        }
    }
    return width;
}

/* Cached in geometry: nested flex/grid boxes would otherwise walk the same subtree once
   per ancestor level. Always includes item's own width -- the one call that must not
   (shrink_floor(), on the flex item itself) goes straight to the uncached core instead,
   since that is a different value for the same node and must not overwrite this cache. */
[[nodiscard]] static double content_min_content_width(layout_node *item)
{
    if (item->geometry.minContentKnown)
        return item->geometry.minContentWidth;

    double width = content_min_content_width_core(item, /* includeOwnWidth */ true);

    item->geometry.minContentWidth = width;
    item->geometry.minContentKnown = true;
    return width;
}

/* A floor under flex-shrink, so a row of items wider than it has room for settles into
   each one narrower rather than crushing some toward zero width. A node's own min-width,
   when it is a number, always wins -- the page's own way of opting out, min-width: 0
   included. Overflow other than visible gives up the automatic minimum outright (the
   content is allowed to be clipped instead of forcing room for itself). Both are about
   this item only, as the one flex-shrink is about to act on -- they must not also zero
   out a descendant's own content_min_content_width() while it is measuring an ancestor's,
   which still has content that needs room regardless of what this item opts out of.
   Otherwise, the automatic minimum size (CSS Flexbox 4.5): the smaller of the item's own
   width and its content -- an own explicit width, such as width: 300px, must not by itself
   floor how far the item can shrink, or a box whose content only needs 80px could never
   get narrower than 300px. But that is about a box whose content is its children: an image
   or other box with a natural size (box_has_natural_size()) has no children to measure --
   content_min_content_width_core() with includeOwnWidth off would then see nothing there at
   all and report 0, crushing it to nothing again, the regression CLAUDE caught in review
   (the original bbc.com bug this floor exists for). For one of those, its own width or
   natural size is its content, so content_min_content_width(item) as it already stands --
   own width included -- is the right floor, not the content-alone measurement. Only a box
   with actual children (no natural size) needs that distinction; every descendant reached
   from there still goes through content_min_content_width(), own width included, same as
   always. Never more than max-width lets through (box_clamp_width). */
[[nodiscard]] static double shrink_floor(layout_node *item)
{
    if (!item->topology.tag)
        return 0;

    double floor;
    if (css_length_has_numeric_value(item->topology.tag->style.minWidth))
        floor = BOXPX(item, minWidth);
    else if (item->topology.tag->style.clipsOverflow)
        floor = 0;
    else if (box_has_natural_size(item))
        floor = content_min_content_width(item);
    else
    {
        double own;
        double content = content_min_content_width_core(item, /* includeOwnWidth */ false);
        floor = box_own_or_natural_width(item, &own) ? fmin(own, content) : content;
    }
    return box_clamp_width(item, floor);
}

/* The same for its height, which is never less than its content takes. */
[[nodiscard]] static double base_height(const layout_node *root, const layout_node *item)
{
    double available, size;
    bool known = box_height(root, &available);
    if (!item->topology.tag || (item->topology.tag->style.flexBasis.unit == CSS_PERCENT && !known))
        return item->geometry.rect.h;
    available = known ? available - box_inset(root, SIDE_TOP) - box_inset(root, SIDE_BOTTOM) : 0;
    if (!basis_size(item, available, box_inset(item, SIDE_TOP) + box_inset(item, SIDE_BOTTOM), &size))
        return item->geometry.rect.h;
    return is_auto(item, item->topology.tag->style.height) ? fmax(size, item->geometry.rect.h) : size;
}

/* What an item of this size becomes when spare space, or a shortage below 0, is shared. */
[[nodiscard]] static double flexed_size(const layout_node *item, double size, double spare, double grows, double shrinks)
{
    if (spare > 0 && grows > 0)
        return size + spare * grow(item) / fmax(grows, 1);
    if (spare < 0 && shrinks > 0)
        return fmax(0, size + spare * shrink(item) * size / shrinks);
    return size;
}

double justify_start(justify_content justify, double spare, int items, double *between)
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

double align_offset(align_items align, double spare, bool autoBefore, bool autoAfter)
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
static void flex_line(layout_node *first, const layout_node *end, double available, double gap)
{
    double used = -gap, grows = 0, shrinks = 0;
    for (const layout_node *item = first; item != end; item = item->topology.next)
    {
        double width = base_width(item, available);
        used += gap + width + horizontal_margins(item);
        grows += grow(item);
        shrinks += shrink(item) * width;
    }
    for (layout_node *item = first; item != end; item = item->topology.next)
    {
        double size = flexed_size(item, base_width(item, available), available - used, grows, shrinks);
        settle_item(item, fmax(size, shrink_floor(item)));
    }
}

/* Places the items from first up to end side by side. They share a line this tall. */
static void place_line(const layout_node *root, layout_node *first, const layout_node *end, double y, double height)
{
    double gap = BOXPX(root, columnGap), used = -gap, between;
    int items = 0, autos = 0;
    for (const layout_node *item = first; item != end; item = item->topology.next)
    {
        used += gap + item->geometry.rect.w + horizontal_margins(item);
        items++;
        if (item->topology.tag)
            autos += css_length_is_auto(item->topology.tag->style.marginleft) + css_length_is_auto(item->topology.tag->style.marginright);
    }
    double spare = box_content_width(root) - used;
    double autoMargin = autos && spare > 0 ? spare / autos : 0;
    double x = root->geometry.rect.x + box_inset(root, SIDE_LEFT) +
               justify_start(root->topology.tag->style.justifyContent, autoMargin > 0 ? 0 : spare, items, &between);

    for (layout_node *item = first; item != end; item = item->topology.next)
    {
        const css_styles *style = item->topology.tag ? &item->topology.tag->style : nullptr;
        bool autoTop = style && css_length_is_auto(style->margintop);
        bool autoBottom = style && css_length_is_auto(style->marginbottom);
        double least = height - vertical_margins(item);
        if (style && root->topology.tag->style.alignItems == ALIGN_STRETCH && css_length_is_auto(style->height) &&
            !autoTop && !autoBottom && least > item->geometry.rect.h)
            stretch_item(item, least);
        finish_item(item);

        if (style && css_length_is_auto(style->marginleft))
            x += autoMargin;
        double spareHeight = height - item->geometry.rect.h - vertical_margins(item);
        move_item(item, x, y + align_offset(root->topology.tag->style.alignItems, spareHeight, autoTop, autoBottom));
        x += item->geometry.rect.w + horizontal_margins(item) + gap + between;
        if (style && css_length_is_auto(style->marginright))
            x += autoMargin;
    }
}

[[nodiscard]] static double line_height(const layout_node *first, const layout_node *end)
{
    double height = 0;
    for (const layout_node *item = first; item != end; item = item->topology.next)
        height = fmax(height, item->geometry.rect.h + vertical_margins(item));
    return height;
}

[[nodiscard]] static double layout_flex_row(layout_node *root, bool intrinsicWidth)
{
    double gap = BOXPX(root, columnGap), total = -gap;
    for (layout_node *item = root->topology.child; item; item = item->topology.next)
    {
        measure_width(item, box_content_width(root));
        total += gap + item->geometry.rect.w + horizontal_margins(item);
    }
    if (!root->topology.child)
        total = 0;
    // During fit-content measurement the parent is still waiting for our width.
    if (intrinsicWidth)
        root->geometry.rect.w = box_clamp_width(root, total + box_inset(root, SIDE_LEFT) + box_inset(root, SIDE_RIGHT));

    double available = box_content_width(root), used = 0;
    int lines = 0;
    for (layout_node *item = root->topology.child; item; item = item->topology.next)
    {
        double width = base_width(item, available) + horizontal_margins(item);
        item->geometry.startsLine = !lines || (root->topology.tag->style.flexWrap && used + gap + width > available + 0.01);
        used = item->geometry.startsLine ? width : used + gap + width;
        lines += item->geometry.startsLine;
    }

    double rowGap = BOXPX(root, rowGap), height = lines ? rowGap * (lines - 1) : 0;
    for (layout_node *first = root->topology.child, *end; first; first = end)
    {
        end = line_end(first);
        flex_line(first, end, available, gap);
        height += line_height(first, end);
    }

    /* A flex box taller than its lines makes each of them taller. */
    double extra = lines ? fmax(0, box_content_height(root, height) - height) / lines : 0;
    double y = root->geometry.rect.y + box_inset(root, SIDE_TOP);
    for (layout_node *first = root->topology.child, *end; first; first = end)
    {
        end = line_end(first);
        double tall = line_height(first, end) + extra;
        place_line(root, first, end, y, tall);
        y += tall + rowGap;
    }
    return height;
}

[[nodiscard]] static double layout_flex_column(layout_node *root, bool intrinsicWidth)
{
    double insets = box_inset(root, SIDE_LEFT) + box_inset(root, SIDE_RIGHT);
    if (intrinsicWidth)
    {
        double widest = 0;
        for (layout_node *item = root->topology.child; item; item = item->topology.next)
        {
            measure_width(item, box_content_width(root));
            widest = fmax(widest, item->geometry.rect.w + horizontal_margins(item));
        }
        root->geometry.rect.w = box_clamp_width(root, widest + insets);
    }

    align_items align = root->topology.tag->style.alignItems;
    double available = box_content_width(root), gap = BOXPX(root, rowGap);
    double height = -gap, grows = 0, shrinks = 0;
    int items = 0, autos = 0;
    for (layout_node *item = root->topology.child; item; item = item->topology.next)
    {
        const css_styles *style = item->topology.tag ? &item->topology.tag->style : nullptr;
        double room = available - horizontal_margins(item);
        bool ownWidth = style && (box_has_own_width(item) || style->fitContent);
        bool stretched = align == ALIGN_STRETCH && !ownWidth &&
                         !(style && (css_length_is_auto(style->marginleft) || css_length_is_auto(style->marginright)));
        measure_width(item, available);
        settle_item(item, stretched || (!ownWidth && item->geometry.rect.w > room) ? room : item->geometry.rect.w);

        double size = base_height(root, item);
        height += gap + size + vertical_margins(item);
        grows += grow(item);
        /* content does not shrink; only a height the style asks for does */
        shrinks += is_auto(item, style ? style->height : (css_length){}) || !style ? 0 : shrink(item) * size;
        items++;
        if (style)
            autos += css_length_is_auto(style->margintop) + css_length_is_auto(style->marginbottom);
    }
    if (!items)
        return 0;

    double spare = box_content_height(root, height) - height, used = -gap;
    for (layout_node *item = root->topology.child; item; item = item->topology.next)
    {
        double size = base_height(root, item);
        bool rigid = spare < 0 && (!item->topology.tag || css_length_is_auto(item->topology.tag->style.height));
        double flexed = rigid ? size : flexed_size(item, size, spare, grows, shrinks);
        if (item->topology.tag && fabs(flexed - item->geometry.rect.h) > 0.01)
        {
            layout_item(item, item->geometry.rect.w, flexed);
            item->geometry.outdated = false;
        }
        finish_item(item);
        used += gap + item->geometry.rect.h + vertical_margins(item);
    }

    double between;
    spare = box_content_height(root, height) - used;
    double autoMargin = autos && spare > 0 ? spare / autos : 0;
    double y = root->geometry.rect.y + box_inset(root, SIDE_TOP) +
               justify_start(root->topology.tag->style.justifyContent, autoMargin > 0 ? 0 : spare, items, &between);
    for (layout_node *item = root->topology.child; item; item = item->topology.next)
    {
        const css_styles *style = item->topology.tag ? &item->topology.tag->style : nullptr;
        if (style && css_length_is_auto(style->margintop))
            y += autoMargin;
        double offset = align_offset(align, available - item->geometry.rect.w - horizontal_margins(item),
                                    style && css_length_is_auto(style->marginleft),
                                    style && css_length_is_auto(style->marginright));
        move_item(item, root->geometry.rect.x + box_inset(root, SIDE_LEFT) + offset, y);
        y += item->geometry.rect.h + vertical_margins(item) + gap + between;
        if (style && css_length_is_auto(style->marginbottom))
            y += autoMargin;
    }
    return height;
}

double flex_layout(layout_node *root, bool fitContent)
{
    return root->topology.tag->style.flexDirection ? layout_flex_column(root, fitContent)
                                          : layout_flex_row(root, fitContent);
}
