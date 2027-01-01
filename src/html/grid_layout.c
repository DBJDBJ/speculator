#include "css/grid.h"
#include "html/formatting.h"
#include <dbj_log.h>

#include <dbj_alloc.h>
#include <dbj_defer.h>

#include <math.h>
#include <stdlib.h>

/* The children of a grid box are its items, as in a flex box. "Track" stands for a column
   or a row. See architecture/feasible/application/css_grid/css_grid.md. */

/* ---------- 1. placing the items ---------- */

/* Which columns or rows an item asks for. Its first is -1 when it leaves that open. */
[[nodiscard]] static grid_span asked_span(const layout_node *item, grid_axis axis)
{
    if (!item->topology.tag)
        return (grid_span){-1, 1};
    grid_line start = item->topology.tag->style.gridLines[axis].start, end = item->topology.tag->style.gridLines[axis].end;
    int spanned = start.kind == GRID_LINE_SPAN ? start.number : end.kind == GRID_LINE_SPAN ? end.number : 1;

    if (start.kind == GRID_LINE_NUMBER && end.kind == GRID_LINE_NUMBER)
    {
        int low = start.number < end.number ? start.number : end.number;
        int high = start.number < end.number ? end.number : start.number;
        return (grid_span){low - 1, high > low ? high - low : 1};
    }
    if (start.kind == GRID_LINE_NUMBER)
        return (grid_span){start.number - 1, spanned};
    if (end.kind == GRID_LINE_NUMBER)
    {
        int first = end.number - 1 - spanned; /* there is nothing before the first line */
        return (grid_span){first > 0 ? first : 0, spanned};
    }
    return (grid_span){-1, spanned};
}

static bool overlap(grid_span one, grid_span other)
{
    return one.first < other.first + other.count && other.first < one.first + one.count;
}

/* An already placed item that stands where item is to go, or nullptr. */
static const layout_node *in_the_way(const layout_node *root, const layout_node *item)
{
    for (const layout_node *other = root->topology.child; other; other = other->topology.next)
        if (other != item && other->geometry.area[GRID_COLUMNS].first >= 0 && other->geometry.area[GRID_ROWS].first >= 0 &&
            overlap(item->geometry.area[GRID_COLUMNS], other->geometry.area[GRID_COLUMNS]) &&
            overlap(item->geometry.area[GRID_ROWS], other->geometry.area[GRID_ROWS]))
            return other;
    return nullptr;
}

[[nodiscard]] static int span_end(grid_span span)
{
    return span.first + span.count;
}

/* Gives every item its columns and rows, and root the number of them. This does not depend
   on any size, so it is done once for a page. */
static void place_items(layout_node *root)
{
    /* Items follow each other along one axis; the grid grows along the other. */
    grid_axis grows = root->topology.tag->style.gridFlow;
    grid_axis along = grows == GRID_ROWS ? GRID_COLUMNS : GRID_ROWS;

    const grid_track_list *given = css_grid_tracks(root->topology.tag, along, false);
    int limit = given && given->count ? given->count : 1;
    for (layout_node *item = root->topology.child; item; item = item->topology.next)
    {
        item->geometry.area[GRID_COLUMNS] = asked_span(item, GRID_COLUMNS);
        item->geometry.area[GRID_ROWS] = asked_span(item, GRID_ROWS);
        int needed = item->geometry.area[along].first < 0 ? item->geometry.area[along].count : span_end(item->geometry.area[along]);
        limit = needed > limit ? needed : limit;
    }

    for (layout_node *item = root->topology.child; item; item = item->topology.next)
    {
        if (item->geometry.area[grows].first < 0 || item->geometry.area[along].first >= 0)
            continue;
        int first = 0;
        const layout_node *other;
        for (item->geometry.area[along].first = 0; (other = in_the_way(root, item)); item->geometry.area[along].first = first)
            first = span_end(other->geometry.area[along]);
        limit = span_end(item->geometry.area[along]) > limit ? span_end(item->geometry.area[along]) : limit;
    }

    int next = 0, line = 0; /* where the search for a free place goes on */
    for (layout_node *item = root->topology.child; item; item = item->topology.next)
    {
        if (item->geometry.area[grows].first >= 0)
            continue;
        grid_span *span = &item->geometry.area[along];
        if (span->first >= 0)
        {
            line += span->first < next;
            for (item->geometry.area[grows].first = line; in_the_way(root, item); item->geometry.area[grows].first = line)
                line++;
        }
        else
        {
            const layout_node *other = nullptr;
            do
            {
                span->first = other ? span_end(other->geometry.area[along]) : next;
                if (span_end(*span) > limit)
                {
                    span->first = 0;
                    line++;
                }
                item->geometry.area[grows].first = line;
                next = span->first;
            } while ((other = in_the_way(root, item)));
        }
        next = span_end(*span);
    }

    for (int axis = 0; axis < gridAxes; axis++)
    {
        given = css_grid_tracks(root->topology.tag, (grid_axis)axis, false);
        root->geometry.tracks[axis] = given ? given->count : 0;
        for (const layout_node *item = root->topology.child; item; item = item->topology.next)
            if (span_end(item->geometry.area[axis]) > root->geometry.tracks[axis])
                root->geometry.tracks[axis] = span_end(item->geometry.area[axis]);
    }
}

/* ---------- 2. and 3. the sizes of columns and rows ---------- */

typedef struct
{
    double least;
    double wanted; /* by its largest size, or by what is in it */
    double share;  /* of the space left; 0 when it takes none */
    bool fixed;    /* whatever is in it */
    bool whole;    /* never less than what is in it */
    bool fills;    /* takes space nothing else wants */
    double size;
    double start;  /* from the edge of the grid */
} track_t;

/* False for a percentage of a size that is not known. */
static bool track_length(const layout_node *root, track_size size, double available, double *length)
{
    if (size.kind != TRACK_LENGTH || (has_percent(size.length) && isinf(available)))
        return false;
    *length = fmax(0, tag_length_of(root->topology.tag, size.length, available));
    return true;
}

static void start_tracks(const layout_node *root, grid_axis axis, double available, int count,
                        track_t tracks[static count])
{
    static const grid_track content = {{.kind = TRACK_CONTENT}, {.kind = TRACK_CONTENT}};
    const grid_track_list *given = css_grid_tracks(root->topology.tag, axis, false);
    const grid_track_list *automatic = css_grid_tracks(root->topology.tag, axis, true);
    int named = given ? given->count : 0;

    for (int i = 0; i < count; i++)
    {
        const grid_track *track = i < named ? &given->tracks[i]
                               : automatic ? &automatic->tracks[(i - named) % automatic->count] : &content;
        double least = 0, most = 0;
        track_length(root, track->least, available, &least);
        bool fixed = track_length(root, track->most, available, &most);
        tracks[i] = (track_t){
            .least = least,
            .wanted = fmax(least, most),
            .share = track->most.kind == TRACK_SHARE ? track->most.share : 0,
            .fixed = fixed,
            .whole = track->least.kind == TRACK_CONTENT && (axis == GRID_ROWS || track->least.content == CONTENT_MAX),
            .fills = track->most.kind == TRACK_CONTENT && track->most.content == CONTENT_AUTO};
    }
}

/* Raises what the tracks under one item want, until size fits in them. */
static void make_room(grid_span span, double size, double gap, int count, track_t tracks[static count])
{
    double shares = 0;
    int last = -1;
    size -= gap * (span.count - 1);
    for (int i = span.first; i < span_end(span); i++)
    {
        size -= tracks[i].wanted;
        shares += tracks[i].share;
        if (!tracks[i].fixed)
            last = i;
    }
    if (size <= 0 || last < 0)
        return;
    if (shares <= 0)
        tracks[last].wanted += size;
    for (int i = span.first; shares > 0 && i < span_end(span); i++)
        tracks[i].wanted += size * tracks[i].share / shares;
}

/* A column's width follows its content when nothing else decides it. */
[[nodiscard]] static bool content_matters(grid_span span, double available, int count, const track_t tracks[static count])
{
    bool open = false;
    for (int i = span.first; i < span_end(span); i++)
    {
        if (tracks[i].share > 0 && isfinite(available))
            return false;
        open = open || !tracks[i].fixed;
    }
    return open;
}

/* What one share comes to. A track whose least size is more than its share keeps that. */
[[nodiscard]] static double share_size(double space, int count, const track_t tracks[static count])
{
    double size = INFINITY;
    for (bool settled = false; !settled;)
    {
        double left = space, shares = 0, before = size;
        for (int i = 0; i < count; i++)
        {
            if (tracks[i].share > 0 && tracks[i].size <= tracks[i].share * before)
                shares += tracks[i].share;
            else
                left -= tracks[i].size;
        }
        size = shares > 0 ? fmax(0, left) / fmax(shares, 1) : 0;
        settled = shares <= 0 || size >= before;
    }
    return size;
}

/* Sets the size of each track, in space without the gaps; INFINITY when it is not known. */
static void size_tracks(double space, bool fill, int count, track_t tracks[static count])
{
    double left = space, shares = 0, unit = 0;
    int fillers = 0, growing = 0;
    for (int i = 0; i < count; i++)
    {
        track_t *track = &tracks[i];
        track->size = track->least;
        left -= track->size;
        shares += track->share;
        fillers += track->fills;
        growing += track->share <= 0 && track->wanted > track->size;
        if (track->share > 0)
            unit = fmax(unit, track->wanted / fmax(track->share, 1));
    }

    /* Towards what they want, all by the same amount. */
    while (growing && left > 0.01)
    {
        double part = left / growing;
        growing = 0;
        for (int i = 0; i < count; i++)
        {
            track_t *track = &tracks[i];
            if (track->share > 0 || track->wanted <= track->size)
                continue;
            double added = fmin(part, track->wanted - track->size);
            track->size = added < part ? track->wanted : track->size + added;
            left -= added;
            growing += track->size < track->wanted;
        }
    }

    if (shares > 0)
    {
        if (isfinite(space))
            unit = share_size(space, count, tracks);
        for (int i = 0; i < count; i++)
            tracks[i].size = fmax(tracks[i].size, unit * tracks[i].share);
    }
    else if (fill && fillers && isfinite(left) && left > 0)
        for (int i = 0; i < count; i++)
            tracks[i].size += tracks[i].fills ? left / fillers : 0;
}

/* Sizes the columns, or the rows once every item has its width. Returns what they take up,
   gaps included. available is INFINITY when it is not known yet. */
static double layout_tracks(layout_node *root, grid_axis axis, double available, int count,
                           track_t tracks[static count])
{
    bool columns = axis == GRID_COLUMNS;
    double gap = columns ? BOXPX(root, columnGap) : BOXPX(root, rowGap);
    start_tracks(root, axis, available, count, tracks);

    /* items in a single track first, so that wider ones ask only for what is missing */
    for (int spanning = 0; spanning < 2; spanning++)
    {
        for (layout_node *item = root->topology.child; item; item = item->topology.next)
        {
            grid_span span = item->geometry.area[axis];
            if ((span.count > 1) != spanning || (columns && !content_matters(span, available, count, tracks)))
                continue;
            if (columns)
                measure_width(item, box_content_width(root));
            double size = columns ? item->geometry.rect.w + horizontal_margins(item)
                                  : item->geometry.rect.h + vertical_margins(item);
            make_room(span, size, gap, count, tracks);
        }
    }
    /* text_word can be put on more lines to fit a narrower column. A row cannot give way. */
    for (int i = 0; i < count; i++)
        if (tracks[i].whole && !tracks[i].fixed)
            tracks[i].least = tracks[i].wanted;

    double gaps = count ? gap * (count - 1) : 0, total = gaps;
    bool fill = !columns || root->topology.tag->style.justifyContent == JUSTIFY_START;
    size_tracks(available - gaps, fill, count, tracks);
    for (int i = 0; i < count; i++)
        total += tracks[i].size;
    return total;
}

static void start_at(double start, double gap, int count, track_t tracks[static count])
{
    for (int i = 0; i < count; i++)
    {
        tracks[i].start = start;
        start += tracks[i].size + gap;
    }
}

/* From the start of an item's first track to the end of its last. */
[[nodiscard]] static double area_size(grid_span span, int count, const track_t tracks[static count])
{
    const track_t *last = &tracks[span_end(span) - 1];
    return last->start + last->size - tracks[span.first].start;
}

/* ---------- 4. the items in their places ---------- */

[[nodiscard]] static align_items own_align(align_items own, align_items box)
{
    return own == ALIGN_AUTO ? box : own;
}

static void set_item_width(const layout_node *root, layout_node *item)
{
    const css_styles *style = item->topology.tag ? &item->topology.tag->style : nullptr;
    double room = fmax(0, item->geometry.areaWidth - horizontal_margins(item));
    align_items justify = own_align(style ? style->justifySelf : ALIGN_AUTO, root->topology.tag->style.justifyItems);
    bool ownWidth = style && (box_has_own_width(item) || style->fitContent);
    bool autoMargin = style && (css_length_is_auto(style->marginleft) || css_length_is_auto(style->marginright));

    if (justify == ALIGN_STRETCH && !ownWidth && !autoMargin)
    {
        settle_item(item, room);
        return;
    }
    measure_width(item, item->geometry.areaWidth);
    settle_item(item, ownWidth ? item->geometry.rect.w : fmin(item->geometry.rect.w, room));
}

static void put_item(const layout_node *root, layout_node *item, double x, double y, double height)
{
    const css_styles *style = item->topology.tag ? &item->topology.tag->style : nullptr;
    const css_styles *box = &root->topology.tag->style;
    align_items align = own_align(style ? style->alignSelf : ALIGN_AUTO, box->alignItems);
    align_items justify = own_align(style ? style->justifySelf : ALIGN_AUTO, box->justifyItems);
    bool autoTop = style && css_length_is_auto(style->margintop);
    bool autoBottom = style && css_length_is_auto(style->marginbottom);
    double room = fmax(0, height - vertical_margins(item));

    /* what has a size of its own, such as a picture, is not stretched */
    if (style && align == ALIGN_STRETCH && css_length_is_auto(style->height) && !box_has_natural_size(item) &&
        !autoTop && !autoBottom && fabs(room - item->geometry.rect.h) > 0.01)
        stretch_item(item, room);
    finish_item(item);

    double spareWidth = item->geometry.areaWidth - item->geometry.rect.w - horizontal_margins(item);
    double spareHeight = height - item->geometry.rect.h - vertical_margins(item);
    move_item(item,
             x + align_offset(justify, spareWidth, style && css_length_is_auto(style->marginleft),
                             style && css_length_is_auto(style->marginright)),
             y + align_offset(align, spareHeight, autoTop, autoBottom));
}

double grid_layout(layout_node *root, bool fitContent)
{
    if (!root->geometry.tracks[GRID_COLUMNS] && !root->geometry.tracks[GRID_ROWS])
        place_items(root);
    int columnCount = root->geometry.tracks[GRID_COLUMNS], rowCount = root->geometry.tracks[GRID_ROWS];
    track_t *columns = DBJ_CALLOC((size_t)columnCount + (size_t)rowCount + 1, sizeof(*columns));
    if (!columns)
    {
        DBJ_FATAL_LOG("Out of memory: grid_layout");
        exit(1);
    }
    defer { DBJ_FREE(columns); }
    track_t *rows = columns + columnCount;

    if (fitContent)
    {
        for (layout_node *item = root->topology.child; item; item = item->topology.next)
            item->geometry.areaWidth = box_content_width(root);
        double wanted = layout_tracks(root, GRID_COLUMNS, INFINITY, columnCount, columns);
        root->geometry.rect.w = box_clamp_width(root, wanted + box_inset(root, SIDE_LEFT) + box_inset(root, SIDE_RIGHT));
    }

    double width = box_content_width(root), between;
    for (layout_node *item = root->topology.child; item; item = item->topology.next)
        item->geometry.areaWidth = width;
    double used = layout_tracks(root, GRID_COLUMNS, width, columnCount, columns);
    double start = justify_start(root->topology.tag->style.justifyContent, width - used, columnCount, &between);
    start_at(start, BOXPX(root, columnGap) + between, columnCount, columns);

    for (layout_node *item = root->topology.child; item; item = item->topology.next)
    {
        item->geometry.areaWidth = area_size(item->geometry.area[GRID_COLUMNS], columnCount, columns);
        set_item_width(root, item);
    }

    /* A box taller than its content by height or min-height has space for its rows to share. */
    double ownHeight;
    double height = layout_tracks(root, GRID_ROWS, INFINITY, rowCount, rows);
    double space = box_content_height(root, height);
    if (box_height(root, &ownHeight) || space > height + 0.01)
        layout_tracks(root, GRID_ROWS, space, rowCount, rows);
    start_at(0, BOXPX(root, rowGap), rowCount, rows);

    double left = root->geometry.rect.x + box_inset(root, SIDE_LEFT);
    double top = root->geometry.rect.y + box_inset(root, SIDE_TOP);
    for (layout_node *item = root->topology.child; item; item = item->topology.next)
        put_item(root, item, left + columns[item->geometry.area[GRID_COLUMNS].first].start,
                top + rows[item->geometry.area[GRID_ROWS].first].start,
                area_size(item->geometry.area[GRID_ROWS], rowCount, rows));
    return height;
}
