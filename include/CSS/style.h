#ifndef CSS_STYLE_H
#define CSS_STYLE_H

#include "CSS/parser.h"

/* Applies the declarations in content[start..start+length) to tag's style: only the
   !important ones, or only the others. */
void parseCSSProperties(dom_node *tag, const char *content, int start, int length, bool important);

#endif
