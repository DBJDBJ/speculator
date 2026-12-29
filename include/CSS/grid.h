#pragma once

/*
    Reading the grid properties. See architecture/feasible/application/css_grid/css_grid.md.
*/

#include "html/dom_node.h"

typedef enum : unsigned char
{
    TRACK_LENGTH,
    TRACK_SHARE,  /* fr */
    TRACK_CONTENT
} track_size_kind;

typedef enum : unsigned char
{
    CONTENT_AUTO, /* also takes space that is left over */
    CONTENT_MIN,
    CONTENT_MAX
} content_size;

typedef struct
{
    track_size_kind kind;
    union {
        css_length length;
        double share;
        content_size content;
    };
} track_size;

/* A column or a row. Both sizes are the same, unless written as minmax(). */
typedef struct
{
    track_size least, most;
} grid_track;

/* One property that lists sizes, as set on one element. */
typedef struct grid_track_list grid_track_list;
struct grid_track_list
{
    grid_track_list *next;
    grid_axis axis;
    bool automatic; /* grid-auto-columns or grid-auto-rows, not a template */
    int count;
    grid_track tracks[];
};

/* Applies the property key to tag. False if it is not one that only grids have. */
[[nodiscard]] bool css_grid_apply(dom_node *tag, const char *key, const char *value);

/* nullptr when tag does not set that property. */
[[nodiscard]] const grid_track_list *css_grid_tracks(const dom_node *tag, grid_axis axis, bool automatic);
void css_grid_tracks_free(grid_track_list *list);

