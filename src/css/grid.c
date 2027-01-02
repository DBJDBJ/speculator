#include "css/grid.h"
#include "css/values.h"
#include <dbj_log.h>

#include <dbj_alloc.h>

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

constexpr int trackLimit = 200;  /* columns or rows in one list */
constexpr int lineLimit = 1000;  /* the furthest line, and the widest span */

const grid_track_list *css_grid_tracks(const dom_node *tag, grid_axis axis, bool automatic)
{
    for (const grid_track_list *list = tag->element.gridTracks; list; list = list->next)
        if (list->axis == axis && list->automatic == automatic)
            return list;
    return nullptr;
}

void css_grid_tracks_free(grid_track_list *list)
{
    for (grid_track_list *next; list; list = next)
    {
        next = list->next;
        DBJ_FREE(list);
    }
}

static void set_tracks(dom_node *tag, grid_axis axis, bool automatic, int count,
                      const grid_track tracks[static count])
{
    size_t size = (size_t)count * sizeof(*tracks);
    grid_track_list *list = DBJ_MALLOC(sizeof(*list) + size);
    if (!list)
    {
        DBJ_FATAL_LOG("Out of memory: set_tracks");
        exit(1);
    }

    grid_track_list **link = &tag->element.gridTracks;
    while (*link && ((*link)->axis != axis || (*link)->automatic != automatic))
        link = &(*link)->next;
    grid_track_list *old = *link;
    *list = (grid_track_list){.next = old ? old->next : nullptr, .axis = axis,
                            .automatic = automatic, .count = count};
    memcpy(list->tracks, tracks, size);
    *link = list;
    DBJ_FREE(old);
}

/* Copies text[0..len) without the white space around it. */
static void copy_part(size_t len, const char text[static len], char out[static cssValueSize])
{
    while (len && isspace((unsigned char)*text))
    {
        text++;
        len--;
    }
    while (len && isspace((unsigned char)text[len - 1]))
        len--;
    memcpy(out, text, len); /* part of a value, which is shorter than cssValueSize */
    out[len] = '\0';
}

/* The first comma or ')' that is not inside another pair of brackets. */
[[nodiscard]] static const char *argument_end(const char *text)
{
    for (int depth = 0; *text && (depth || (*text != ',' && *text != ')')); text++)
        depth += (*text == '(') - (*text == ')');
    return text;
}

[[nodiscard]] static bool read_track_size(const char *text, track_size *size)
{
    static const struct { const char *name; content_size content; } names[] = {
        {"auto", CONTENT_AUTO}, {"min-content", CONTENT_MIN}, {"max-content", CONTENT_MAX}};
    for (size_t i = 0; i < sizeof(names) / sizeof(*names); i++)
    {
        if (!strcasecmp(text, names[i].name))
        {
            *size = (track_size){.kind = TRACK_CONTENT, .content = names[i].content};
            return true;
        }
    }

    char *end;
    double number = strtod(text, &end);
    if (end != text && (number < 0 || !isfinite(number)))
        return false;
    if (end != text && !strcasecmp(end, "fr"))
    {
        *size = (track_size){.kind = TRACK_SHARE, .share = number};
        return true;
    }
    /* css_length_read() takes a word it does not know for auto */
    css_length length;
    if ((end == text && strncasecmp(text, "calc(", 5)) || !css_length_read(text, &length))
        return false;
    *size = (track_size){.kind = TRACK_LENGTH, .length = length};
    return true;
}

[[nodiscard]] static bool read_track(const char *text, grid_track *track)
{
    char part[cssValueSize];
    if (strncasecmp(text, "minmax(", 7))
    {
        if (!read_track_size(text, &track->most))
            return false;
        track->least = track->most;
        if (track->most.kind == TRACK_SHARE)
            track->least = (track_size){.kind = TRACK_CONTENT, .content = CONTENT_AUTO};
        return true;
    }

    const char *first = text + 7, *comma = argument_end(first);
    if (*comma != ',')
        return false;
    const char *end = argument_end(comma + 1);
    if (*end != ')')
        return false;
    copy_part((size_t)(comma - first), first, part);
    if (!read_track_size(part, &track->least) || track->least.kind == TRACK_SHARE)
        return false;
    copy_part((size_t)(end - comma - 1), comma + 1, part);
    return read_track_size(part, &track->most);
}

/* Adds the sizes listed in value to tracks. False if one of them is not supported. */
[[nodiscard]] static bool read_tracks(const char *value, bool repeated, int *count, grid_track tracks[static trackLimit])
{
    while (*(value += strspn(value, " \t\r\n")))
    {
        const char *end = css_value_part_end(value);
        char part[cssValueSize];
        copy_part((size_t)(end - value), value, part);
        value = end;

        if (strncasecmp(part, "repeat(", 7))
        {
            if (*count == trackLimit || !read_track(part, &tracks[*count]))
                return false;
            ++*count;
            continue;
        }

        char *comma, *close = strrchr(part, ')');
        long times = strtol(part + 7, &comma, 10);
        comma += strspn(comma, " \t\r\n");
        if (repeated || !close || *comma != ',' || times < 1 || times > trackLimit)
            return false;
        *close = '\0';
        int first = *count;
        if (!read_tracks(comma + 1, true, count, tracks))
            return false;
        int group = *count - first;
        if (!group || group * times > trackLimit - first)
            return false;
        for (; *count < first + group * times; ++*count)
            tracks[*count] = tracks[*count - group];
    }
    return true;
}

static void apply_tracks(dom_node *tag, grid_axis axis, bool automatic, const char *value)
{
    grid_track tracks[trackLimit];
    int count = 0;
    bool none = !automatic && !strcasecmp(value, "none");
    if (none || (read_tracks(value, false, &count, tracks) && count))
        set_tracks(tag, axis, automatic, count, tracks);
}

/* auto, a line number, or "span" and a number */
static bool read_line(const char *text, grid_line *line)
{
    if (!strcasecmp(text, "auto"))
    {
        *line = (grid_line){.kind = GRID_LINE_AUTO};
        return true;
    }
    bool span = !strncasecmp(text, "span", 4) && isspace((unsigned char)text[4]);
    char *end;
    long number = strtol(text + (span ? 5 : 0), &end, 10);
    if (*end || number < 1)
        return false;
    *line = (grid_line){.kind = span ? GRID_LINE_SPAN : GRID_LINE_NUMBER,
                       .number = number < lineLimit ? (int)number : lineLimit};
    return true;
}

/* grid-column or grid-row: <start>, or <start> / <end> */
static void apply_lines(grid_lines *lines, const char *value)
{
    char part[cssValueSize];
    grid_lines given = {};
    size_t slash = strcspn(value, "/");
    copy_part(slash, value, part);
    if (!read_line(part, &given.start))
        return;
    if (value[slash])
    {
        copy_part(strlen(value + slash + 1), value + slash + 1, part);
        if (!read_line(part, &given.end))
            return;
    }
    *lines = given;
}

/* grid-area: <row-start> [/ <column-start> [/ <row-end> [/ <column-end>]]] -- named grid
   areas are not supported (no grid-template-areas), so this only ever carries line numbers
   or span, the same values grid-row/grid-column themselves take. Anything left out keeps
   its initial value (auto), not whatever rows/columns already had: the shorthand, on an
   element that sets it, resets all four the same way grid-row/grid-column reset start and
   end together above. */
static void apply_area(grid_lines *rows, grid_lines *columns, const char *value)
{
    char part[cssValueSize];
    grid_line given[4] = {};
    int count = 0;
    const char *cur = value;
    for (; count < 4; count++)
    {
        size_t slash = strcspn(cur, "/");
        copy_part(slash, cur, part);
        if (!read_line(part, &given[count]))
            return;
        if (!cur[slash])
        {
            count++;
            break;
        }
        cur += slash + 1;
    }
    *rows = (grid_lines){.start = given[0], .end = given[2]};
    *columns = (grid_lines){.start = given[1], .end = given[3]};
}

bool css_grid_apply(dom_node *tag, const char *key, const char *value)
{
    css_styles *style = &tag->style;
    grid_lines *columns = &style->gridLines[GRID_COLUMNS], *rows = &style->gridLines[GRID_ROWS];

    if (!strcasecmp(key, "grid-template-columns"))
        apply_tracks(tag, GRID_COLUMNS, false, value);
    else if (!strcasecmp(key, "grid-template-rows"))
        apply_tracks(tag, GRID_ROWS, false, value);
    else if (!strcasecmp(key, "grid-auto-columns"))
        apply_tracks(tag, GRID_COLUMNS, true, value);
    else if (!strcasecmp(key, "grid-auto-rows"))
        apply_tracks(tag, GRID_ROWS, true, value);
    else if (!strcasecmp(key, "grid-column"))
        apply_lines(columns, value);
    else if (!strcasecmp(key, "grid-row"))
        apply_lines(rows, value);
    else if (!strcasecmp(key, "grid-area"))
        apply_area(rows, columns, value);
    else if (!strcasecmp(key, "grid-column-start"))
        read_line(value, &columns->start);
    else if (!strcasecmp(key, "grid-column-end"))
        read_line(value, &columns->end);
    else if (!strcasecmp(key, "grid-row-start"))
        read_line(value, &rows->start);
    else if (!strcasecmp(key, "grid-row-end"))
        read_line(value, &rows->end);
    else if (!strcasecmp(key, "grid-auto-flow"))
    {
        if (!strcasecmp(value, "row") || !strcasecmp(value, "column"))
            style->gridFlow = strcasecmp(value, "row") ? GRID_COLUMNS : GRID_ROWS;
    }
    else
        return false;
    return true;
}
