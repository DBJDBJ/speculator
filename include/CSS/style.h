#pragma once

#include "CSS/parser.h"

/* Which declarations a pass applies: custom properties or ordinary ones, and of
   those the !important ones or the others. */
typedef struct css_pass { bool custom, important; } css_pass;

/* Applies the pass's own declarations in content[start..start+length) to tag. fontCache
   dedupes any font-family value this resolves against the machine's installed fonts --
   see architecture/feasible/application/fonts_solution/fonts_solution.md. */
void parse_css_properties(dom_node *tag, const char *content, int start, int length, css_pass pass,
                        css_font_cache *fontCache);

/* What tag starts with before any rule applies: inherited properties as its parent
   has them, the root's defaults if it has none, and everything else zero. */
[[nodiscard]] css_styles css_inherited_style(const dom_node *tag);

