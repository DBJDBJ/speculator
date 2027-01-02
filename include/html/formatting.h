#pragma once

#include "css/parser.h"
#include "html/layout.h"

/* For lengths that no percentage reaches, such as font-size and letter-spacing. */
[[nodiscard]] double tag_length_px(const dom_node *tag, css_length length, const char *property);
/* For a box's own margins, padding, gaps and sizes: a percentage is of the content width
   of the box around it. */
[[nodiscard]] double box_length_px(const layout_node *node, css_length length);
/* Whole pixels, and at least one when there is a border at all, as in Firefox. */
[[nodiscard]] double border_px(const dom_node *tag, box_side side);
/* From an edge of the box to its content: the border and the padding on that side. */
[[nodiscard]] double box_inset(const layout_node *node, box_side side);
/* The whole box, border and padding included. False when it depends on the content instead. */
[[nodiscard]] bool box_height(const layout_node *node, double *height);
/* The height for the content of node, when what is in it comes to contentHeight: that,
   unless height or min-height say otherwise. */
[[nodiscard]] double box_content_height(const layout_node *node, double contentHeight);
void set_box_height(layout_node *node, double height);
/* A run on lines no wider than available; INFINITY makes run as wide as its content. */
void layout_run(layout_node *run, double x, double y, double available);
[[nodiscard]] bool box_has_own_width(const layout_node *node);
/* Same question box_has_own_width() answers, but with the width itself: node's own CSS
   width, or its natural/intrinsic size when CSS sets none. False (width untouched) when
   neither applies -- its width comes from its content instead. */
[[nodiscard]] bool box_own_or_natural_width(const layout_node *node, double *width);
[[nodiscard]] double box_content_width(const layout_node *node);
[[nodiscard]] double box_clamp_width(const layout_node *node, double width);
[[nodiscard]] bool has_percent(css_length length);
[[nodiscard]] bool css_length_has_numeric_value(css_length length);
/* Puts the content of run on lines no wider than available, starting at run's layout.x and
   .y. Sets its layout.h and returns the width of the widest line. */
[[nodiscard]] double ifc_layout(layout_node *run, double available);
/* Lays out a box that stands in a line, at 0, 0. */
void layout_inline_box(layout_node *node);
/* Moves an already laid out node with everything in it. */
void move_layout(layout_node *node, double byX, double byY);
/* Moves what transform moves, once everything else is in its place. */
void translate_boxes(layout_node *node);
/* Lays out the content of root, whose layout.x, .y and .w are already set. With fitContent
   layout.w is not known yet, and is set here. Returns the content's height. */
[[nodiscard]] double flex_layout(layout_node *root, bool fitContent);

/* The same for a grid box. */
[[nodiscard]] double grid_layout(layout_node *root, bool fitContent);
/* A length of tag's, where a percentage is of whole. */
[[nodiscard]] double tag_length_of(const dom_node *tag, css_length length, double whole);
/* Something drawn from more than its children, such as a picture. */
[[nodiscard]] bool box_has_natural_size(const layout_node *node);

/* The items of a flex or grid box, src/html/flex_layout.c: */
[[nodiscard]] double horizontal_margins(const layout_node *item);
[[nodiscard]] double vertical_margins(const layout_node *item);
/* Sets item's layout.w to the width it has when nothing limits its content. */
void measure_width(layout_node *item, double available);
/* Sets item's layout.w and .h for this width and no height asked for. What is in the item
   may not be in place before finish_item(). */
void settle_item(layout_node *item, double width);
/* Gives a settled item another height. */
void stretch_item(layout_node *item, double height);
void finish_item(layout_node *item);
/* x and y are for the corner of its margins. */
void move_item(layout_node *item, double x, double y);
/* justify-content: where the first item starts, and how much more there is between two. */
[[nodiscard]] double justify_start(justify_content justify, double spare, int items, double *between);
/* Where an item goes in the space around it. Auto margins come first. */
[[nodiscard]] double align_offset(align_items align, double spare, bool autoBefore, bool autoAfter);

#define CSSPX(tag, property) tag_length_px((tag), (tag)->style.property, #property)
#define BOXPX(node, property) box_length_px((node), (node)->topology.tag->style.property)
#define CSS_SPECIFIED(tag, property) (!css_length_is_auto((tag)->style.property))
#define CSS_NUMERIC(tag, property) (css_length_has_numeric_value((tag)->style.property))
