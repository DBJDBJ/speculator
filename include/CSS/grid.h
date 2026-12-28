#ifndef CSS_GRID_H
#define CSS_GRID_H

/*
    Reading the grid properties. See architecture/feasible/application/css_grid/css_grid.md.
*/

#include "HTML/dom_node.h"

typedef enum
{
    TRACK_LENGTH,
    TRACK_SHARE,  /* fr */
    TRACK_CONTENT
} TrackSizeKind;

typedef enum
{
    CONTENT_AUTO, /* also takes space that is left over */
    CONTENT_MIN,
    CONTENT_MAX
} ContentSize;

typedef struct
{
    TrackSizeKind kind;
    union {
        CSSLength length;
        double share;
        ContentSize content;
    };
} TrackSize;

/* A column or a row. Both sizes are the same, unless written as minmax(). */
typedef struct
{
    TrackSize least, most;
} GridTrack;

/* One property that lists sizes, as set on one element. */
typedef struct GridTrackList GridTrackList;
struct GridTrackList
{
    GridTrackList *next;
    GridAxis axis;
    bool automatic; /* grid-auto-columns or grid-auto-rows, not a template */
    int count;
    GridTrack tracks[];
};

/* Applies the property key to tag. False if it is not one that only grids have. */
bool css_grid_apply(dom_node *tag, const char *key, const char *value);

/* nullptr when tag does not set that property. */
const GridTrackList *css_grid_tracks(const dom_node *tag, GridAxis axis, bool automatic);
void css_grid_tracks_free(GridTrackList *list);

#endif
