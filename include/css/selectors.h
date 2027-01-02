#pragma once

/*
    Stylesheet rules: parsing them (src/css/parser.c) and matching them
    against the DOM (src/css/selectors.c).
    See architecture/feasible/application/css_selectors/css_selectors.md.

    Every slice here points into the stylesheet text the rule was parsed
    from: that text must outlive the rules (css_style_node's normalizedCSS does).
*/

#include "css/font_face.h"
#include "css/media.h"
#include "html/dom_node.h"
#include <dbj_result.h>

typedef enum : unsigned char
{
    CSS_PART_ANY,
    CSS_PART_TAG,
    CSS_PART_CLASS,
    CSS_PART_ID,
    CSS_PART_ATTR_PRESENT,
    CSS_PART_ATTR_EQUALS,
    CSS_PART_ROOT,
    CSS_PART_FIRST_CHILD,
    CSS_PART_LAST_CHILD
} css_part_kind;

/* How a part is joined to the one before it. The first part has none before
   it: its join is CSS_JOIN_SAME and is never read. */
typedef enum : unsigned char
{
    CSS_JOIN_SAME,
    CSS_JOIN_CHILD,
    CSS_JOIN_DESCENDANT
} css_join;

/* What the rule styles: the matched element, or one of its pseudo-elements. */
typedef enum : unsigned char
{
    CSS_TARGET_ELEMENT,
    CSS_TARGET_BEFORE,
    CSS_TARGET_AFTER
} css_target;

/* Every standard CSS attribute-selector operator. EQUALS is also [attr=value]'s
   own kind; the rest only ever appear inside an ATTR_EQUALS part. */
typedef enum : unsigned char
{
    CSS_ATTR_EQUALS,    /* [attr=value] */
    CSS_ATTR_WORD,      /* [attr~=value]: value is one of attr's space-separated words */
    CSS_ATTR_LANG,      /* [attr|=value]: value, or value followed by "-" */
    CSS_ATTR_PREFIX,    /* [attr^=value] */
    CSS_ATTR_SUFFIX,    /* [attr$=value] */
    CSS_ATTR_SUBSTRING  /* [attr*=value] */
} css_attr_op;

typedef struct css_part
{
    css_part_kind kind;
    css_join join;
    union
    {
        dbj_str_slice name;                     /* TAG, CLASS, ID, ATTR_PRESENT */
        struct { dbj_str_slice name, value; css_attr_op op; } attr;  /* ATTR_EQUALS */
    };
} css_part;

typedef struct css_rule css_rule;
struct css_rule
{
    css_rule *next;
    const css_media *media;       /* used only while this holds; nullptr: always */
    dbj_str_slice declarations;   /* between the braces, braces excluded */
    css_target target;
    /* Which rule wins when two set the same property: the higher number, or the
       later rule if equal. 10 bits each for ids, then classes, then tags. */
    unsigned specificity;
    size_t part_count;            /* never 0 */
    css_part parts[];             /* one allocation holds the rule and its parts */
};

/* In stylesheet order, with the conditions the rules point to. first and last are nullptr
   when there are no rules. */
typedef struct css_rule_list
{
    css_rule *first, *last;
    css_media_list media;
    css_font_face_list fontFaces;
} css_rule_list;

DBJ_MAKERESULT_DECL(CssRules, css_rule_list);
typedef CssRulesResult css_rules_result; /* OK: r.ok.my_value. ERR: r.err.{code,location,message} */

typedef enum : unsigned short
{
    CSS_RULES_ERR_NONE = 0,
    CSS_RULES_ERR_ALLOC_FAILED,
} css_rules_error;

/* text must have no comments. media is the condition of the whole stylesheet; empty for
   none. No condition holds until css_media_update(). FATAL when out of memory; nothing else fails:
   a selector or an @ block that is not supported is left out. */
[[nodiscard]] css_rules_result css_rules_parse(size_t len, const char text[static len], dbj_str_slice media);
void css_rules_free(css_rule *rules);

/* Gives every element in root's tree the matching rules whose condition holds, weakest first: by
   specificity, then in list order. False when out of memory. */
[[nodiscard]] bool css_rules_match(dom_node *root, const css_rule *rules);

