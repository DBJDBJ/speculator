#include "html/formatting.h"
#include "html/dom_node.h"
#include "renderer/renderer.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static double tag_font_size_px(const dom_node *tag)
{
    if (!tag)
        return 16;

    double parentFontSize = tag_font_size_px(tag->parent);
    css_length size = tag->style.fontsize;
    if (css_length_is_auto(size))
        return parentFontSize;

    return css_length_to_pixels(size, parentFontSize, WINDOW_W, WINDOW_H,
                             parentFontSize, 16);
}

double tag_length_px(const dom_node *tag, css_length length, const char *property)
{
    if (!tag)
        return 0;

    double parentFontSize = tag_font_size_px(tag->parent);
    double basis = !strcmp(property, "fontsize") ? parentFontSize : WINDOW_W;

    /* em is this element's own font size, except where that is what is being set. */
    double fontSize = !strcmp(property, "fontsize") ? parentFontSize : tag_font_size_px(tag);
    return css_length_to_pixels(length, basis, WINDOW_W, WINDOW_H, fontSize, 16);
}

double tag_length_of(const dom_node *tag, css_length length, double whole)
{
    return css_length_to_pixels(length, has_percent(length) ? whole : 0, WINDOW_W, WINDOW_H, tag_font_size_px(tag), 16);
}

bool css_length_has_numeric_value(css_length length)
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
        return true;
    case CSS_AUTO:
    case CSS_FIT_CONTENT:
    case CSS_MIN_CONTENT:
    case CSS_MAX_CONTENT:
        return false;
    }

    return false;
}

/* The nearest box around node that stands for an element, not an anonymous wrapper. */
[[nodiscard]] static const layout_node *containing_box(const layout_node *node)
{
    const layout_node *box = node->topology.parent;
    while (box && !box->topology.tag)
        box = box->topology.parent;
    return box;
}

/* 0 while box is being measured to fit its content: its own width is not known yet. */
double box_content_width(const layout_node *box)
{
    double width = box->geometry.rect.w - box_inset(box, SIDE_LEFT) - box_inset(box, SIDE_RIGHT);
    return width > 0 ? width : 0;
}

[[nodiscard]] static double containing_width(const layout_node *node)
{
    const layout_node *box = containing_box(node);
    if (box && box == node->topology.parent && box->topology.tag->style.displayInner == DISPLAY_INNER_GRID)
        return node->geometry.areaWidth;
    return box ? box_content_width(box) : WINDOW_W;
}

bool has_percent(css_length length)
{
    return length.unit == CSS_PERCENT || (length.unit == CSS_CALC && length.calc.percent != 0);
}

double box_length_px(const layout_node *node, css_length length)
{
    return css_length_to_pixels(length, has_percent(length) ? containing_width(node) : 0,
                             WINDOW_W, WINDOW_H, tag_font_size_px(node->topology.tag), 16);
}

double border_px(const dom_node *tag, box_side side)
{
    const css_border *border = &tag->style.border[side];
    double width = border->shown ? tag_length_px(tag, border->width, "border") : 0;
    return width <= 0 ? 0 : width < 1 ? 1 : floor(width);
}

double box_inset(const layout_node *node, box_side side)
{
    double padding = 0;
    switch (side)
    {
    case SIDE_TOP:
        padding = BOXPX(node, paddingtop);
        break;
    case SIDE_RIGHT:
        padding = BOXPX(node, paddingright);
        break;
    case SIDE_BOTTOM:
        padding = BOXPX(node, paddingbottom);
        break;
    case SIDE_LEFT:
        padding = BOXPX(node, paddingleft);
        break;
    }
    return border_px(node->topology.tag, side) + padding;
}

/* A width or height as written, to the size of the whole box. */
[[nodiscard]] static double whole_box(const layout_node *node, double size, double insets)
{
    if (!node->topology.tag->style.borderBox)
        return size + insets;
    return size > insets ? size : insets;
}

[[nodiscard]] static double horizontal_insets(const layout_node *node)
{
    return box_inset(node, SIDE_LEFT) + box_inset(node, SIDE_RIGHT);
}

[[nodiscard]] static double vertical_insets(const layout_node *node)
{
    return box_inset(node, SIDE_TOP) + box_inset(node, SIDE_BOTTOM);
}

/* A percentage of a width that is still being measured counts as not set. */
[[nodiscard]] static bool width_is_known(const layout_node *node, css_length length)
{
    return css_length_has_numeric_value(length) && (!has_percent(length) || containing_width(node) > 0);
}

double box_clamp_width(const layout_node *node, double width)
{
    if (width_is_known(node, node->topology.tag->style.maxWidth))
    {
        double limit = whole_box(node, BOXPX(node, maxWidth), horizontal_insets(node));
        width = width < limit ? width : limit;
    }
    if (width_is_known(node, node->topology.tag->style.minWidth))
    {
        double limit = whole_box(node, BOXPX(node, minWidth), horizontal_insets(node));
        width = width > limit ? width : limit;
    }
    return width;
}

/* Shared by box_height() (style.height) and, for a replaced element with an intrinsic ratio
   but no intrinsic width/height of its own, box_width()'s reading of style.maxHeight. */
[[nodiscard]] static bool box_length_height(const layout_node *node, css_length length, double *height)
{
    if (!css_length_has_numeric_value(length))
        return false;

    /* A percentage needs a box around it whose own height does not depend on its content. */
    double basis = WINDOW_H;
    const layout_node *box = containing_box(node);
    if (has_percent(length) && box)
    {
        if (!box_height(box, &basis))
            return false;
        basis -= vertical_insets(box);
    }
    double size = css_length_to_pixels(length, basis, WINDOW_W, WINDOW_H, tag_font_size_px(node->topology.tag), 16);
    *height = whole_box(node, size, vertical_insets(node));
    return true;
}

bool box_height(const layout_node *node, double *height)
{
    return box_length_height(node, node->topology.tag->style.height, height);
}

/* The number an attribute starts with, or fallback when there is none above 0. */
[[nodiscard]] static double number_attr(const dom_node *tag, const char *name, double fallback)
{
    const dom_attr *attr = dom_attr_find(tag->element.attrs, name);
    char text[16] = {0};
    if (attr)
        memcpy(text, slice_ptr(attr->value), SDL_min(slice_len(attr->value), sizeof(text) - 1));
    double number = strtod(text, nullptr);
    return number > 0 && !strchr(text, '%') ? number : fallback;
}

/* Width divided by height of an svg's viewBox="left top width height"; 0 without one. */
[[nodiscard]] static double view_box_ratio(const dom_node *tag)
{
    const dom_attr *attr = dom_attr_find(tag->element.attrs, "viewBox");
    char text[64] = {0};
    double left, top, width, height;
    if (attr)
        memcpy(text, slice_ptr(attr->value), SDL_min(slice_len(attr->value), sizeof(text) - 1));
    for (char *at = text; *at; at++)
        if (*at == ',')
            *at = ' ';
    if (sscanf(text, "%lf %lf %lf %lf", &left, &top, &width, &height) != 4 || width <= 0 || height <= 0)
        return 0;
    return width / height;
}

/* The size of something that is drawn from more than its children, when CSS sets none. */
typedef struct
{
    double width, height;
    double ratio;     /* width / height, kept when CSS sets only one of them; 0 for none */
    bool intrinsic;   /* a real size the element itself carries (a loaded image, explicit
                          width/height attributes), not just the 300x150 CSS default for a
                          replaced element that says nothing at all -- box_width() only
                          stretches to fill its container in the latter case: an <img> with
                          no CSS width must keep its own pixel size, never the room around
                          it, but an <svg> with only a viewBox and no width/height attribute
                          has no real size of its own to keep. */
} natural_size_t;

[[nodiscard]] static bool natural_size(const dom_node *tag, natural_size_t *size)
{
    if (tag->kind != DOM_ELEMENT)
        return false;
    *size = (natural_size_t){300, 150, 0, false}; /* what HTML gives to those that do not say */
    const html_element *html = &tag->element.html;
    if (html->enum_ == HTML_ELEMENT_IMG)
    {
        if (html->img.pixelWidth > 0 && html->img.pixelHeight > 0)
        {
            *size = (natural_size_t){html->img.pixelWidth, html->img.pixelHeight, 0, true};
            size->ratio = size->width / size->height;
            return true;
        }
        /* Not arrived yet (pixelWidth == 0), or failed (picture_failed, negative,
           src/browser/pictures.c) -- either way, only room the page itself asks for; a
           failed picture falling through to the loaded branch above used the stale 300x150
           default still sitting in *size from this function's own top, with intrinsic left
           false, wrongly tripping box_width()'s fill-container branch below. */
        double width = number_attr(tag, "width", 0), height = number_attr(tag, "height", 0);
        bool known = width > 0 && height > 0;
        *size = known ? (natural_size_t){width, height, width / height, true} : (natural_size_t){};
        return true;
    }
    if (html->enum_ == HTML_ELEMENT_SVG || html->enum_ == HTML_ELEMENT_CANVAS)
    {
        /* ratio here is a genuine aspect constraint -- an svg's viewBox, or width/height
           attributes when both are given even without one -- or none (0) -- never the
           300x150 default's own ratio, which is not a constraint at all, just two numbers
           nothing asked for. box_width()'s fill-container branch depends on that: it must
           trigger only for an svg with a real viewBox and no size of its own, never for an
           attribute-less canvas or a viewBox-less svg, both of which keep 300x150 -- but
           both width and height given (intrinsic true either way) keeps it off regardless,
           so a genuine ratio there is safe: an <svg width=24 height=24> with only a CSS
           width set still needs its height derived from that width, same as an <img>'s own
           pixel ratio would. */
        double ratio = html->enum_ == HTML_ELEMENT_SVG ? view_box_ratio(tag) : 0;
        double width = number_attr(tag, "width", 0), height = number_attr(tag, "height", 0);
        size->width = width > 0 ? width : ratio > 0 && height > 0 ? height * ratio : 300;
        size->height = height > 0 ? height : ratio > 0 ? size->width / ratio : 150;
        size->ratio = ratio > 0 ? ratio : width > 0 && height > 0 ? width / height : 0;
        size->intrinsic = width > 0 || height > 0;
        return true;
    }
    return html->enum_ == HTML_ELEMENT_IFRAME || html->enum_ == HTML_ELEMENT_VIDEO ||
           html->enum_ == HTML_ELEMENT_AUDIO;
}

/* The width this box has whatever its content and surroundings, before max-width. */
[[nodiscard]] static bool box_width(const layout_node *node, double *width)
{
    double insets = horizontal_insets(node);
    double height;
    natural_size_t natural;

    if (!node->topology.tag->style.fitContent && width_is_known(node, node->topology.tag->style.width))
        *width = whole_box(node, BOXPX(node, width), insets);
    else if (!natural_size(node->topology.tag, &natural))
        return false;
    else if (natural.ratio > 0 && box_height(node, &height))
        *width = (height - vertical_insets(node)) * natural.ratio + insets;
    else if (natural.ratio > 0 && !natural.intrinsic && containing_width(node) > 0)
    {
        /* No real size of its own (an <svg> with a viewBox but no width/height attribute,
           most of all) and no own height either -- CSS2.1 10.3.4's suggested sizing for a
           block-level replaced element with only an intrinsic ratio: fill the width the
           container offers, as an ordinary block with width: auto would, then derive height
           from the ratio. A max-height then still applies, the same as it would to any
           other box -- derive the width that ratio-matches it instead, when that leaves
           less room than filling the container would. */
        double available = containing_width(node) - BOXPX(node, marginleft) - BOXPX(node, marginright);
        double maxHeightPx;
        if (available > 0 && box_length_height(node, node->topology.tag->style.maxHeight, &maxHeightPx))
        {
            double limitedWidth = (maxHeightPx - vertical_insets(node)) * natural.ratio + insets;
            if (limitedWidth < available)
                available = limitedWidth;
        }
        *width = available > 0 ? available : 0;
    }
    else
        *width = natural.width + insets;
    return true;
}

bool box_has_natural_size(const layout_node *node)
{
    natural_size_t ignored;
    return natural_size(node->topology.tag, &ignored);
}

bool box_has_own_width(const layout_node *node)
{
    double ignored;
    return box_width(node, &ignored);
}

bool box_own_or_natural_width(const layout_node *node, double *width)
{
    return box_width(node, width);
}

[[nodiscard]] static double whole_height(const layout_node *node, double contentHeight)
{
    double height;
    natural_size_t natural;
    if (!box_height(node, &height))
    {
        height = vertical_insets(node);
        if (natural_size(node->topology.tag, &natural))
            height += natural.ratio > 0 ? box_content_width(node) / natural.ratio : natural.height;
        else
            height += contentHeight;
    }
    if (!has_percent(node->topology.tag->style.minHeight))
    {
        double least = whole_box(node, BOXPX(node, minHeight), vertical_insets(node));
        if (height < least)
            height = least;
    }
    return height;
}

double box_content_height(const layout_node *node, double contentHeight)
{
    return whole_height(node, contentHeight) - vertical_insets(node);
}

[[nodiscard]] static bool is_in_line(const layout_node *node)
{
    switch (node->topology.behavior)
    {
    case BEHAVIOR_BOX_TEXT_LINE_CONTENT:
    case BEHAVIOR_PLAINTEXT_TEXT_LINE_CONTENT:
    case BEHAVIOR_LINEBREAK_TEXT_LINE_CONTENT:
    case BEHAVIOR_LISTMARKER_TEXT_LINE_CONTENT:
        return true;
    case BEHAVIOR_BOX_ORDINARY_NONE:
    case BEHAVIOR_BOX_FLEXGRID_NONE:
    case BEHAVIOR_TEXTRUN_ORDINARY_OWNS:
    case BEHAVIOR_TEXTRUN_FLEXGRID_OWNS:
        return false;
    }
    __builtin_unreachable(); /* no fake return; the switch has no default */
}

/* The left margin; auto ones share the space left over, which centres the box. Inside a
   flex or grid box or a line that space is not this box's to take. */
[[nodiscard]] static double left_margin(const layout_node *node)
{
    const css_styles *style = &node->topology.tag->style;
    if (!css_length_is_auto(style->marginleft) || is_in_line(node) || node->topology.behavior == BEHAVIOR_BOX_FLEXGRID_NONE)
        return BOXPX(node, marginleft);

    double space = containing_width(node) - node->geometry.rect.w - BOXPX(node, marginright);
    if (space <= 0)
        return 0;
    return css_length_is_auto(style->marginright) ? space / 2 : space;
}

/* Returns the content's height. With fitContent this also sets node's width. */
static double layout_content(layout_node *node, bool fitContent)
{
    if (node->topology.tag->style.displayInner == DISPLAY_INNER_FLEX)
        return flex_layout(node, fitContent);
    if (node->topology.tag->style.displayInner == DISPLAY_INNER_GRID)
        return grid_layout(node, fitContent);

    double width = 0, height = 0;
    bfc_layout(node->topology.child, node->geometry.rect.x + box_inset(node, SIDE_LEFT),
              node->geometry.rect.y + box_inset(node, SIDE_TOP), &width, &height, fitContent, 0);
    if (fitContent)
        node->geometry.rect.w = box_clamp_width(node, width + horizontal_insets(node));
    return height;
}

// borderBoxY is this box's final border-box top: the caller has already
// resolved margin collapsing with whatever came before, so this box's own
// margin-top is not added again here.
static void layout_block(layout_node *node, double x, double borderBoxY, bool fitContent)
{
    double width;
    bool fit = false;
    if (box_width(node, &width))
        node->geometry.rect.w = box_clamp_width(node, width);
    else if (fitContent || node->topology.tag->style.fitContent)
    {
        node->geometry.rect.w = 0;
        fit = true;
    }
    else
    {
        width = containing_width(node) - BOXPX(node, marginleft) - BOXPX(node, marginright);
        node->geometry.rect.w = box_clamp_width(node, width > 0 ? width : 0);
    }

    node->geometry.rect.x = x + (fit ? BOXPX(node, marginleft) : left_margin(node));
    node->geometry.rect.y = borderBoxY;

    double contentHeight = layout_content(node, fit);
    if (fit)
    {
        /* The width is known only now. Content that was measured wider than there is room
           for has to wrap, and content of a centred box has to move -- min-width can widen
           a fitted box just as well as max-width can narrow one, and layout_content()
           already applied both through box_clamp_width() above, so both need the same
           re-layout at the box's real, final width. */
        bool limited = width_is_known(node, node->topology.tag->style.maxWidth) ||
                        width_is_known(node, node->topology.tag->style.minWidth);
        double room = containing_width(node) - BOXPX(node, marginleft) - BOXPX(node, marginright);
        if (is_in_line(node) && room > 0 && node->geometry.rect.w > room)
        {
            node->geometry.rect.w = room;
            limited = true;
        }
        double left = x + left_margin(node);
        if (left != node->geometry.rect.x || limited)
        {
            node->geometry.rect.x = left;
            contentHeight = layout_content(node, 0);
        }
    }

    node->geometry.rect.h = whole_height(node, contentHeight);
}

static void set_pixels(layout_rect *layout)
{
    layout->r.x = (int)lround(layout->x);
    layout->r.y = (int)lround(layout->y);
    layout->r.w = (int)lround(layout->x + layout->w) - layout->r.x;
    layout->r.h = (int)lround(layout->y + layout->h) - layout->r.y;
}

void set_box_height(layout_node *node, double height)
{
    node->geometry.rect.h = height;
    set_pixels(&node->geometry.rect);
}

void layout_inline_box(layout_node *node)
{
    layout_block(node, 0, 0, 1);
    set_pixels(&node->geometry.rect);
}

void move_layout(layout_node *node, double byX, double byY)
{
    node->geometry.rect.x += byX;
    node->geometry.rect.y += byY;
    set_pixels(&node->geometry.rect);
    for (text_line_node *line = node->geometry.textLines; line; line = line->next)
    {
        line->baseline += byY;
        for (positioned_word *item = line->text; item; item = item->next)
        {
            item->layout.x += byX;
            item->layout.y += byY;
        }
    }
    for (layout_node *child = node->topology.child; child; child = child->topology.next)
        move_layout(child, byX, byY);
}

void translate_boxes(layout_node *node)
{
    for (; node; node = node->topology.next)
    {
        translate_boxes(node->topology.child);
        if (node->topology.type != LAYOUT_BOX)
            continue;
        const css_styles *style = &node->topology.tag->style;
        double fontSize = tag_font_size_px(node->topology.tag);
        double byX = css_length_to_pixels(style->translateX, node->geometry.rect.w, WINDOW_W, WINDOW_H, fontSize, 16);
        double byY = css_length_to_pixels(style->translateY, node->geometry.rect.h, WINDOW_W, WINDOW_H, fontSize, 16);
        if (byX != 0 || byY != 0)
            move_layout(node, byX, byY);
    }
}

/* text-align is set on the element around the run. */
static void apply_text_align(layout_node *run)
{
    double alignment = run->topology.parent->topology.tag->style.textalign.value;
    if (alignment <= 0)
        return;

    double factor = alignment >= 2 ? 1.0 : 0.5;
    for (text_line_node *line = run->geometry.textLines; line; line = line->next)
    {
        double offset = (run->geometry.rect.w - line->width) * factor;
        if (offset <= 0)
            continue;
        for (positioned_word *item = line->text; item; item = item->next)
        {
            item->layout.x += offset;
            if (item->node->topology.type == LAYOUT_BOX)
                move_layout(item->node, offset, 0);
        }
    }
}

void layout_run(layout_node *run, double x, double y, double available)
{
    run->geometry.rect.x = x;
    run->geometry.rect.y = y;
    double widest = ifc_layout(run, available);
    run->geometry.rect.w = isinf(available) ? widest : available;
    apply_text_align(run);
}

void bfc_layout(layout_node *root, double x, double y, double *w, double *h, bool fitContent, bool onlyOne)
{
    if (!root)
        return;

    layout_node *node = root;
    double offY = y;
    // The open bottom margin of whichever in-flow sibling came before this
    // one, not yet applied to offY: adjacent vertical margins collapse to
    // the larger of the two instead of stacking, so the actual gap is
    // resolved (max, not sum) only once the next sibling's own margin-top
    // is known.
    double pendingMarginBottom = 0;

    while (node)
    {
        if (node->topology.type == LAYOUT_BOX)
        {
            double marginTop = BOXPX(node, margintop);
            double collapsedTop = marginTop > pendingMarginBottom ? marginTop : pendingMarginBottom;

            layout_block(node, x, offY + collapsedTop, fitContent);

            offY = node->geometry.rect.y + node->geometry.rect.h;
            pendingMarginBottom = BOXPX(node, marginbottom);

            double outerWidth = node->geometry.rect.w + BOXPX(node, marginleft) + BOXPX(node, marginright);
            if (outerWidth > *w)
            {
                *w = outerWidth;
            }
        }
        else
        {
            layout_run(node, x, offY + pendingMarginBottom, fitContent ? INFINITY : containing_width(node));
            pendingMarginBottom = 0;

            if (node->geometry.rect.w > *w)
            {
                *w = node->geometry.rect.w;
            }

            offY = node->geometry.rect.y + node->geometry.rect.h;
        }

        set_pixels(&node->geometry.rect);

        if (onlyOne)
        {
            break;
        }
        node = node->topology.next;
    }

    *h = (offY + pendingMarginBottom) - y;
}
