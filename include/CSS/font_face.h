#ifndef CSS_FONT_FACE_H
#define CSS_FONT_FACE_H

/*
    The @font-face rules a page declared: a family name and its src list, parsed here
    (CSS/parser.c calls css_font_face_add() for each @font-face block found), fetched by
    browser/font_faces.c -- see
    architecture/feasible/application/fonts_solution/fonts_solution.md.
*/

#include "HTML/dom_node.h" /* dbj_str_slice */

typedef struct css_font_face css_font_face;
struct css_font_face
{
    css_font_face *next;
    dbj_str_slice family;  /* this rule's font-family value, as written, e.g. "Lato" */
    dbj_str_slice srcList; /* this rule's src value, as written: one or more url()/format() */
    /* Written only by the main thread (browser/font_faces.c's updateFontFaces(), once its
       own fetch thread is done with this family) -- never read until then, so this needs
       no lock. nullptr: not fetched yet, nothing loadable was found, or the fetch failed. */
    unsigned char *bytes;
    size_t size;
};

/* Every @font-face rule of one page, in stylesheet order. */
typedef struct { css_font_face *first, *last; } css_font_face_list;

/* Adds one @font-face rule's family and src to list. False only on allocation failure. */
bool css_font_face_add(css_font_face_list *list, dbj_str_slice family, dbj_str_slice src);
void css_font_face_free(css_font_face *list);

#endif
