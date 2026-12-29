#include "html/formatting.h"
#include "html/dom_node.h"
#include "renderer/renderer.h"
#include "utils/dbj_config.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static double tagFontSizePx(const dom_node *tag)
{
    if (!tag)
        return 16;

    double parentFontSize = tagFontSizePx(tag->parent);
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

    double parentFontSize = tagFontSizePx(tag->parent);
    double basis = !strcmp(property, "fontsize") ? parentFontSize : WINDOW_W;

    /* em is this element's own font size, except where that is what is being set. */
    double fontSize = !strcmp(property, "fontsize") ? parentFontSize : tagFontSizePx(tag);
    return css_length_to_pixels(length, basis, WINDOW_W, WINDOW_H, fontSize, 16);
}

double tag_length_of(const dom_node *tag, css_length length, double whole)
{
    return css_length_to_pixels(length, has_percent(length) ? whole : 0, WINDOW_W, WINDOW_H, tagFontSizePx(tag), 16);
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
static const layout_node *containingBox(const layout_node *node)
{
    const layout_node *box = node->parent;
    while (box && !box->tag)
        box = box->parent;
    return box;
}

/* 0 while box is being measured to fit its content: its own width is not known yet. */
double box_content_width(const layout_node *box)
{
    double width = box->layout.w - box_inset(box, SIDE_LEFT) - box_inset(box, SIDE_RIGHT);
    return width > 0 ? width : 0;
}

static double containingWidth(const layout_node *node)
{
    const layout_node *box = containingBox(node);
    if (box && box == node->parent && box->tag->style.displayInner == DISPLAY_INNER_GRID)
        return node->areaWidth;
    return box ? box_content_width(box) : WINDOW_W;
}

bool has_percent(css_length length)
{
    return length.unit == CSS_PERCENT || (length.unit == CSS_CALC && length.calc.percent != 0);
}

double box_length_px(const layout_node *node, css_length length)
{
    return css_length_to_pixels(length, has_percent(length) ? containingWidth(node) : 0,
                             WINDOW_W, WINDOW_H, tagFontSizePx(node->tag), 16);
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
    return border_px(node->tag, side) + padding;
}

/* A width or height as written, to the size of the whole box. */
static double wholeBox(const layout_node *node, double size, double insets)
{
    if (!node->tag->style.borderBox)
        return size + insets;
    return size > insets ? size : insets;
}

static double horizontalInsets(const layout_node *node)
{
    return box_inset(node, SIDE_LEFT) + box_inset(node, SIDE_RIGHT);
}

static double verticalInsets(const layout_node *node)
{
    return box_inset(node, SIDE_TOP) + box_inset(node, SIDE_BOTTOM);
}

/* A percentage of a width that is still being measured counts as not set. */
static bool widthIsKnown(const layout_node *node, css_length length)
{
    return css_length_has_numeric_value(length) && (!has_percent(length) || containingWidth(node) > 0);
}

double box_clamp_width(const layout_node *node, double width)
{
    if (!widthIsKnown(node, node->tag->style.maxWidth))
        return width;
    double limit = wholeBox(node, BOXPX(node, maxWidth), horizontalInsets(node));
    return width < limit ? width : limit;
}

bool box_height(const layout_node *node, double *height)
{
    css_length length = node->tag->style.height;
    if (!css_length_has_numeric_value(length))
        return false;

    /* A percentage needs a box around it whose own height does not depend on its content. */
    double basis = WINDOW_H;
    const layout_node *box = containingBox(node);
    if (has_percent(length) && box)
    {
        if (!box_height(box, &basis))
            return false;
        basis -= verticalInsets(box);
    }
    double size = css_length_to_pixels(length, basis, WINDOW_W, WINDOW_H, tagFontSizePx(node->tag), 16);
    *height = wholeBox(node, size, verticalInsets(node));
    return true;
}

/* The number an attribute starts with, or fallback when there is none above 0. */
static double numberAttr(const dom_node *tag, const char *name, double fallback)
{
    const dom_attr *attr = dom_attr_find(tag->element.attrs, name);
    char text[16] = {0};
    if (attr)
        memcpy(text, slice_ptr(attr->value), SDL_min(slice_len(attr->value), sizeof(text) - 1));
    double number = strtod(text, nullptr);
    return number > 0 && !strchr(text, '%') ? number : fallback;
}

/* Width divided by height of an svg's viewBox="left top width height"; 0 without one. */
static double viewBoxRatio(const dom_node *tag)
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
    double ratio; /* width / height, kept when CSS sets only one of them; 0 for none */
} NaturalSize;

static bool naturalSize(const dom_node *tag, NaturalSize *size)
{
    if (tag->kind != DOM_ELEMENT)
        return false;
    *size = (NaturalSize){300, 150, 0}; /* what HTML gives to those that do not say */
    const html_element *html = &tag->element.html;
    if (html->enum_ == HTML_ELEMENT_IMG)
    {
        if (html->img.pixelWidth > 0 && html->img.pixelHeight > 0)
            *size = (NaturalSize){html->img.pixelWidth, html->img.pixelHeight, 0};
        else if (html->img.pixelWidth == 0 && dbj_config.render_images)
        {
            /* Not here yet: only room the page itself asks for. */
            double width = numberAttr(tag, "width", 0), height = numberAttr(tag, "height", 0);
            bool known = width > 0 && height > 0;
            *size = known ? (NaturalSize){width, height, width / height} : (NaturalSize){};
            return true;
        }
        size->ratio = size->width / size->height;
        return true;
    }
    if (html->enum_ == HTML_ELEMENT_SVG || html->enum_ == HTML_ELEMENT_CANVAS)
    {
        double ratio = html->enum_ == HTML_ELEMENT_SVG ? viewBoxRatio(tag) : 0;
        double width = numberAttr(tag, "width", 0), height = numberAttr(tag, "height", 0);
        size->width = width > 0 ? width : ratio > 0 && height > 0 ? height * ratio : 300;
        size->height = height > 0 ? height : ratio > 0 ? size->width / ratio : 150;
        size->ratio = ratio > 0 ? ratio : size->width / size->height;
        return true;
    }
    return html->enum_ == HTML_ELEMENT_IFRAME || html->enum_ == HTML_ELEMENT_VIDEO ||
           html->enum_ == HTML_ELEMENT_AUDIO;
}

/* The width this box has whatever its content and surroundings, before max-width. */
static bool boxWidth(const layout_node *node, double *width)
{
    double insets = horizontalInsets(node);
    double height;
    NaturalSize natural;

    if (!node->tag->style.fitContent && widthIsKnown(node, node->tag->style.width))
        *width = wholeBox(node, BOXPX(node, width), insets);
    else if (!naturalSize(node->tag, &natural))
        return false;
    else if (natural.ratio > 0 && box_height(node, &height))
        *width = (height - verticalInsets(node)) * natural.ratio + insets;
    else
        *width = natural.width + insets;
    return true;
}

bool box_has_natural_size(const layout_node *node)
{
    NaturalSize ignored;
    return naturalSize(node->tag, &ignored);
}

bool box_has_own_width(const layout_node *node)
{
    double ignored;
    return boxWidth(node, &ignored);
}

static double wholeHeight(const layout_node *node, double contentHeight)
{
    double height;
    NaturalSize natural;
    if (!box_height(node, &height))
    {
        height = verticalInsets(node);
        if (naturalSize(node->tag, &natural))
            height += natural.ratio > 0 ? box_content_width(node) / natural.ratio : natural.height;
        else
            height += contentHeight;
    }
    if (!has_percent(node->tag->style.minHeight))
    {
        double least = wholeBox(node, BOXPX(node, minHeight), verticalInsets(node));
        if (height < least)
            height = least;
    }
    return height;
}

double box_content_height(const layout_node *node, double contentHeight)
{
    return wholeHeight(node, contentHeight) - verticalInsets(node);
}

static bool isInLine(const layout_node *node)
{
    return node->parent && node->parent->type == LAYOUT_RUN;
}

/* The left margin; auto ones share the space left over, which centres the box. Inside a
   flex or grid box or a line that space is not this box's to take. */
static double leftMargin(const layout_node *node)
{
    const css_styles *style = &node->tag->style;
    const layout_node *box = containingBox(node);
    if (!css_length_is_auto(style->marginleft) || isInLine(node) ||
        (box && (box->tag->style.displayInner == DISPLAY_INNER_FLEX ||
                 box->tag->style.displayInner == DISPLAY_INNER_GRID)))
        return BOXPX(node, marginleft);

    double space = containingWidth(node) - node->layout.w - BOXPX(node, marginright);
    if (space <= 0)
        return 0;
    return css_length_is_auto(style->marginright) ? space / 2 : space;
}

/* Returns the content's height. With fitContent this also sets node's width. */
static double layoutContent(layout_node *node, bool fitContent)
{
    if (node->tag->style.displayInner == DISPLAY_INNER_FLEX)
        return flex_layout(node, fitContent);
    if (node->tag->style.displayInner == DISPLAY_INNER_GRID)
        return grid_layout(node, fitContent);

    double width = 0, height = 0;
    bfc_layout(node->child, node->layout.x + box_inset(node, SIDE_LEFT),
              node->layout.y + box_inset(node, SIDE_TOP), &width, &height, fitContent, 0);
    if (fitContent)
        node->layout.w = box_clamp_width(node, width + horizontalInsets(node));
    return height;
}

// borderBoxY is this box's final border-box top: the caller has already
// resolved margin collapsing with whatever came before, so this box's own
// margin-top is not added again here.
static void layoutBlock(layout_node *node, double x, double borderBoxY, bool fitContent)
{
    double width;
    bool fit = false;
    if (boxWidth(node, &width))
        node->layout.w = box_clamp_width(node, width);
    else if (fitContent || node->tag->style.fitContent)
    {
        node->layout.w = 0;
        fit = true;
    }
    else
    {
        width = containingWidth(node) - BOXPX(node, marginleft) - BOXPX(node, marginright);
        node->layout.w = box_clamp_width(node, width > 0 ? width : 0);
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

    node->layout.h = wholeHeight(node, contentHeight);
}

static void setPixels(layout_rect *layout)
{
    layout->r.x = (int)lround(layout->x);
    layout->r.y = (int)lround(layout->y);
    layout->r.w = (int)lround(layout->x + layout->w) - layout->r.x;
    layout->r.h = (int)lround(layout->y + layout->h) - layout->r.y;
}

void set_box_height(layout_node *node, double height)
{
    node->layout.h = height;
    setPixels(&node->layout);
}

void layout_inline_box(layout_node *node)
{
    layoutBlock(node, 0, 0, 1);
    setPixels(&node->layout);
}

void move_layout(layout_node *node, double byX, double byY)
{
    node->layout.x += byX;
    node->layout.y += byY;
    setPixels(&node->layout);
    for (line_node *line = node->lines; line; line = line->next)
    {
        line->baseline += byY;
        for (positioned_word *item = line->text; item; item = item->next)
        {
            item->layout.x += byX;
            item->layout.y += byY;
        }
    }
    for (layout_node *child = node->child; child; child = child->next)
        move_layout(child, byX, byY);
}

void translate_boxes(layout_node *node)
{
    for (; node; node = node->next)
    {
        translate_boxes(node->child);
        if (node->type != LAYOUT_BOX)
            continue;
        const css_styles *style = &node->tag->style;
        double fontSize = tagFontSizePx(node->tag);
        double byX = css_length_to_pixels(style->translateX, node->layout.w, WINDOW_W, WINDOW_H, fontSize, 16);
        double byY = css_length_to_pixels(style->translateY, node->layout.h, WINDOW_W, WINDOW_H, fontSize, 16);
        if (byX != 0 || byY != 0)
            move_layout(node, byX, byY);
    }
}

/* text-align is set on the element around the run. */
static void applyTextAlign(layout_node *run)
{
    double alignment = run->parent->tag->style.textalign.value;
    if (alignment <= 0)
        return;

    double factor = alignment >= 2 ? 1.0 : 0.5;
    for (line_node *line = run->lines; line; line = line->next)
    {
        double offset = (run->layout.w - line->width) * factor;
        if (offset <= 0)
            continue;
        for (positioned_word *item = line->text; item; item = item->next)
        {
            item->layout.x += offset;
            if (item->node->type == LAYOUT_BOX)
                move_layout(item->node, offset, 0);
        }
    }
}

void layout_run(layout_node *run, double x, double y, double available)
{
    run->layout.x = x;
    run->layout.y = y;
    double widest = ifc_layout(run, available);
    run->layout.w = isinf(available) ? widest : available;
    applyTextAlign(run);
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
            layout_run(node, x, offY + pendingMarginBottom, fitContent ? INFINITY : containingWidth(node));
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
