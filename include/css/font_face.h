#pragma once

/*
    The @font-face rules a page declared: a family name and its src list, parsed here
    (css/parser.c calls css_font_face_add() for each @font-face block found), fetched by
    browser/font_faces.c -- see
    architecture/feasible/application/fonts_solution/fonts_solution.md.
*/

#include "html/dom_node.h" /* dbj_str_slice */

typedef struct css_font_face css_font_face;
struct css_font_face
{
    css_font_face *next;
    dbj_str_slice family;  /* this rule's font-family value, as written, e.g. "Lato" */
    dbj_str_slice srcList; /* this rule's src value, as written: one or more url()/format() */
    /* This rule's own font-style/font-weight descriptors -- a family with several faces
       (Google Fonts, most of all) lists one @font-face per style/weight combination under
       the same family name; match_font_face() (src/css/declarations.c) picks among them by
       these, not just by family. Absent in the rule: normal, 400, same as the CSS default. */
    bool italic;
    double weight;
    /* Written only by the main thread (browser/font_faces.c's update_font_faces(), once its
       own fetch thread is done with this family) -- never read until then, so this needs
       no lock. nullptr: not fetched yet, nothing loadable was found, or the fetch failed. */
    unsigned char *bytes;
    size_t size;
};

/* Every @font-face rule of one page, in stylesheet order. */
typedef struct { css_font_face *first, *last; } css_font_face_list;

/* Adds one @font-face rule's family, src, style and weight to list. False only on allocation
   failure. */
bool css_font_face_add(css_font_face_list *list, dbj_str_slice family, dbj_str_slice src, bool italic,
                        double weight);
void css_font_face_free(css_font_face *list);

