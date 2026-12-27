#ifndef CSS_STYLE_H
#define CSS_STYLE_H

#include "CSS/parser.h"

/* Which declarations a pass applies: custom properties or ordinary ones, and of
   those the !important ones or the others. */
typedef struct css_pass { bool custom, important; } css_pass;

/* Applies the pass's own declarations in content[start..start+length) to tag. */
void parseCSSProperties(dom_node *tag, const char *content, int start, int length, css_pass pass);

#endif
