#include "css/font_face.h"

#include <dbj_alloc.h>

bool css_font_face_add(css_font_face_list *list, dbj_str_slice family, dbj_str_slice src, bool italic,
                        double weight)
{
    css_font_face *face = DBJ_MALLOC(sizeof(*face));
    if (!face)
        return false;
    *face = (css_font_face){.family = family, .srcList = src, .italic = italic, .weight = weight};

    if (list->last)
        list->last->next = face;
    else
        list->first = face;
    list->last = face;
    return true;
}

void css_font_face_free(css_font_face *list)
{
    for (css_font_face *next; list; list = next)
    {
        next = list->next;
        DBJ_FREE(list->bytes);
        DBJ_FREE(list);
    }
}
