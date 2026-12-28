#ifndef CSS_MEDIA_H
#define CSS_MEDIA_H

/*
    The conditions of @media blocks and media attributes.
    See architecture/feasible/application/css_media/css_media.md.
*/

#include "HTML/dom_node.h" /* dbj_str_slice */

typedef enum : unsigned char
{
    MEDIA_KNOWN,      /* nothing changes the answer while Speculator runs */
    MEDIA_WINDOW_SIZE
} css_media_kind;

typedef struct
{
    css_media_kind kind;
    bool startsQuery; /* the tests up to the next one that does must all hold */
    bool negated;     /* the whole query; set on its first test */
    union
    {
        bool known;
        struct { bool vertical, largest; double pixels; } size;
    };
} css_media_test;

/* Holds when one of its queries does, and outer as well. */
typedef struct css_media css_media;
struct css_media
{
    css_media *next;
    const css_media *outer; /* of the block around it; nullptr for none */
    bool holds;             /* set by css_media_update() */
    int count;              /* 0 for an empty condition, which always holds */
    css_media_test tests[];
};

/* Every outer comes before what is inside it. */
typedef struct css_media_list { css_media *first, *last; } css_media_list;

/* Adds the condition text to list. nullptr when out of memory; nothing else fails: a query
   that is not supported never holds. text must be followed by a character no number has. */
const css_media *css_media_add(css_media_list *list, dbj_str_slice text, const css_media *outer);
/* Works out every condition for a page area of this size. True if one of them changed. */
bool css_media_update(css_media *list, double width, double height);
void css_media_free(css_media *list);

#endif
