#ifndef HTML_FORMATTING_H
#define HTML_FORMATTING_H

#include "CSS/parser.h"
#include "HTML/layout.h"

/* For lengths that no percentage reaches, such as font-size and letter-spacing. */
double tagLengthPx(const dom_node *tag, CSSLength length, const char *property);
/* For a box's own margins, padding, gaps and sizes: a percentage is of the content width
   of the box around it. */
double boxLengthPx(const LayoutNode *node, CSSLength length);
/* Whole pixels, and at least one when there is a border at all, as in Firefox. */
double borderPx(const dom_node *tag, BoxSide side);
/* From an edge of the box to its content: the border and the padding on that side. */
double boxInset(const LayoutNode *node, BoxSide side);
/* The whole box, border and padding included. False when it depends on the content instead. */
bool boxHeight(const LayoutNode *node, double *height);
/* The height for the content of node, when what is in it comes to contentHeight: that,
   unless height or min-height say otherwise. */
double boxContentHeight(const LayoutNode *node, double contentHeight);
void setBoxHeight(LayoutNode *node, double height);
/* A run on lines no wider than available; INFINITY makes run as wide as its content. */
void layoutRun(LayoutNode *run, double x, double y, double available);
bool boxHasOwnWidth(const LayoutNode *node);
double boxContentWidth(const LayoutNode *node);
double boxClampWidth(const LayoutNode *node, double width);
bool hasPercent(CSSLength length);
int cssLengthHasNumericValue(CSSLength length);
/* Puts the content of run on lines no wider than available, starting at run's layout.x and
   .y. Sets its layout.h and returns the width of the widest line. */
double IFCLayout(LayoutNode *run, double available);
/* Lays out a box that stands in a line, at 0, 0. */
void layoutInlineBox(LayoutNode *node);
/* Moves an already laid out node with everything in it. */
void moveLayout(LayoutNode *node, double byX, double byY);
/* Moves what transform moves, once everything else is in its place. */
void translateBoxes(LayoutNode *node);
/* Lays out the content of root, whose layout.x, .y and .w are already set. With fitContent
   layout.w is not known yet, and is set here. Returns the content's height. */
double FlexLayout(LayoutNode *root, int fitContent);

/* The same for a grid box. */
double GridLayout(LayoutNode *root, int fitContent);
/* A length of tag's, where a percentage is of whole. */
double tagLengthOf(const dom_node *tag, CSSLength length, double whole);
/* Something drawn from more than its children, such as a picture. */
bool boxHasNaturalSize(const LayoutNode *node);

/* The items of a flex or grid box, src/HTML/flex_layout.c: */
double horizontalMargins(const LayoutNode *item);
double verticalMargins(const LayoutNode *item);
/* Sets item's layout.w to the width it has when nothing limits its content. */
void measureWidth(LayoutNode *item, double available);
/* Sets item's layout.w and .h for this width and no height asked for. What is in the item
   may not be in place before finishItem(). */
void settleItem(LayoutNode *item, double width);
/* Gives a settled item another height. */
void stretchItem(LayoutNode *item, double height);
void finishItem(LayoutNode *item);
/* x and y are for the corner of its margins. */
void moveItem(LayoutNode *item, double x, double y);
/* justify-content: where the first item starts, and how much more there is between two. */
double justifyStart(JustifyContent justify, double spare, int items, double *between);
/* Where an item goes in the space around it. Auto margins come first. */
double alignOffset(AlignItems align, double spare, bool autoBefore, bool autoAfter);

#define CSSPX(tag, property) tagLengthPx((tag), (tag)->style.property, #property)
#define BOXPX(node, property) boxLengthPx((node), (node)->tag->style.property)
#define CSS_SPECIFIED(tag, property) (!cssLengthIsAuto((tag)->style.property))
#define CSS_NUMERIC(tag, property) (cssLengthHasNumericValue((tag)->style.property))

#endif
