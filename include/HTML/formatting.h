#ifndef HTML_FORMATTING_H
#define HTML_FORMATTING_H

#include "CSS/parser.h"
#include "HTML/layout.h"

/* For lengths that no percentage reaches, such as font-size and border. */
double tagLengthPx(const dom_node *tag, CSSLength length, const char *property);
/* For a box's own margins, padding, gaps and sizes: a percentage is of the content width
   of the box around it. */
double boxLengthPx(const LayoutNode *node, CSSLength length);
/* The whole box, padding included. False when it depends on the content instead. */
bool boxHeight(const LayoutNode *node, double *height);
bool boxHasOwnWidth(const LayoutNode *node);
double boxContentWidth(const LayoutNode *node);
double boxClampWidth(const LayoutNode *node, double width);
int cssLengthHasNumericValue(CSSLength length);
void IFCLayout(LayoutNode *root, LayoutNode *parent, double x, double y, double *w, double *h, int fitContent);
/* Lays out the content of root, whose layout.x, .y and .w are already set. With fitContent
   layout.w is not known yet, and is set here. Returns the content's height. */
double FlexLayout(LayoutNode *root, int fitContent);

#define CSSPX(tag, property) tagLengthPx((tag), (tag)->style.property, #property)
#define BOXPX(node, property) boxLengthPx((node), (node)->tag->style.property)
#define CSS_SPECIFIED(tag, property) (!cssLengthIsAuto((tag)->style.property))
#define CSS_NUMERIC(tag, property) (cssLengthHasNumericValue((tag)->style.property))

#endif
