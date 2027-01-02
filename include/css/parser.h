#pragma once

#include <SDL2/SDL.h>
#include <SDL2/SDL2_gfxPrimitives.h>

typedef enum : unsigned char {
    DISPLAY_OUTER_BLOCK,
    DISPLAY_OUTER_INLINE,
    DISPLAY_OUTER_RUN_IN,
    DISPLAY_OUTER_NONE
} display_outer;

typedef enum : unsigned char {
    DISPLAY_INNER_FLOW,
    DISPLAY_INNER_FLOW_ROOT,
    DISPLAY_INNER_FLEX,
    DISPLAY_INNER_GRID,
    DISPLAY_INNER_TABLE,
    DISPLAY_INNER_RUBY
} display_inner;

typedef enum : unsigned char {
    CSS_AUTO,
    CSS_PX,
    CSS_PERCENT,
    CSS_VW,
    CSS_VH,
    CSS_EM,
    CSS_REM,
    CSS_PT,
    CSS_FIT_CONTENT,
    CSS_MIN_CONTENT,
    CSS_MAX_CONTENT,
    CSS_NUMBER, /* line-height only: so many times the font size */
    CSS_CALC
} css_unit;

/* What a calc() comes to: this many of each unit, added up. */
typedef struct css_calc
{
    float px, percent, vw, vh, em, rem;
} css_calc;

/* Tagged by unit: calc for CSS_CALC, value for all the others. */
typedef struct css_length{
    css_unit unit;
    union
    {
        double value;
        css_calc calc;
    };
} css_length;

[[nodiscard]] static inline css_length make_css_length(double value, css_unit unit)
{
    return (css_length){.unit = unit, .value = value};
}

[[nodiscard]] static inline bool css_length_is_auto(css_length length)
{
    return length.unit == CSS_AUTO;
}

[[nodiscard]] static inline double css_length_to_pixels(css_length length, double percentageBasis,
                                       double viewportWidth, double viewportHeight,
                                       double fontSize, double rootFontSize)
{
    switch (length.unit)
    {
    case CSS_PX:
        return length.value;
    case CSS_PERCENT:
        return percentageBasis * length.value / 100.0;
    case CSS_VW:
        return viewportWidth * length.value / 100.0;
    case CSS_VH:
        return viewportHeight * length.value / 100.0;
    case CSS_EM:
        return fontSize * length.value;
    case CSS_REM:
        return rootFontSize * length.value;
    case CSS_NUMBER:
        return fontSize * length.value;
    case CSS_PT:
        return length.value * 96.0 / 72.0;
    case CSS_CALC:
        return length.calc.px +
               percentageBasis * length.calc.percent / 100.0 +
               viewportWidth * length.calc.vw / 100.0 +
               viewportHeight * length.calc.vh / 100.0 +
               fontSize * length.calc.em +
               rootFontSize * length.calc.rem;
    case CSS_AUTO:
    case CSS_FIT_CONTENT:
    case CSS_MIN_CONTENT:
    case CSS_MAX_CONTENT:
        return 0;
    }
    return 0;
}

typedef enum : unsigned char
{
    JUSTIFY_START,
    JUSTIFY_CENTER,
    JUSTIFY_END,
    JUSTIFY_SPACE_BETWEEN,
    JUSTIFY_SPACE_AROUND,
    JUSTIFY_SPACE_EVENLY
} justify_content;

typedef enum : unsigned char
{
    ALIGN_STRETCH,
    ALIGN_START, /* baseline too, for now */
    ALIGN_CENTER,
    ALIGN_END,
    ALIGN_AUTO /* for one item: as the box around it says */
} align_items;

typedef enum : unsigned char
{
    GRID_COLUMNS,
    GRID_ROWS
} grid_axis;

constexpr int gridAxes = 2;

typedef enum : unsigned char
{
    GRID_LINE_AUTO,
    GRID_LINE_NUMBER, /* the first line is 1 */
    GRID_LINE_SPAN    /* this many columns or rows */
} grid_line_kind;

typedef struct
{
    grid_line_kind kind;
    int number;
} grid_line;

/* Where an item is asked to start and end, along one axis of the grid. */
typedef struct
{
    grid_line start, end;
} grid_lines;

typedef enum : unsigned char
{
    POSITION_STATIC,
    POSITION_RELATIVE,
    POSITION_ABSOLUTE,
    POSITION_FIXED,
    POSITION_STICKY
} css_position;

typedef struct css_font_face css_font_face;

/* This machine's own default sans-serif (resolved once via fontconfig, see
   system_default_font_path()), a font fontconfig matched for a name the page itself
   asked for, or one the page fetched itself with @font-face -- see
   architecture/feasible/application/fonts_solution/fonts_solution.md. */
typedef enum : unsigned char
{
    FONT_DEFAULT, /* also when a page names no font, or none of these, and no system match */
    FONT_SYSTEM,  /* systemFontPath below points into the page's tab_t.fontCache */
    FONT_FACE     /* face below points into the page's tab_t.fontFaces, bytes already fetched */
} css_font_family_tag;

typedef struct
{
    css_font_family_tag tag;
    union
    {
        const char *systemFontPath;  /* tag == FONT_SYSTEM */
        const css_font_face *face;   /* tag == FONT_FACE */
    };
} css_font_family;

/* One font-family value fontconfig has resolved for this page, and the file it resolved to
   (empty: looked up, no system match found). Up to systemFontCacheMax distinct values per
   page; past that, later ones fall back to a bundled font rather than grow the cache. */
constexpr int systemFontCacheMax = 16;

typedef struct
{
    char family[64];
    char path[256];
} css_system_font_match;

typedef struct
{
    css_system_font_match entries[systemFontCacheMax];
    int count;
    /* This page's own @font-face rules, set fresh before every parse_css() call -- checked
       before a fontconfig match, so an author's declared font outranks a system guess. Not
       owned here: tab_t.fontFaces owns the list. */
    css_font_face *fontFaces;
} css_font_cache;

typedef enum : unsigned char
{
    SIDE_TOP,
    SIDE_RIGHT,
    SIDE_BOTTOM,
    SIDE_LEFT
} box_side;

constexpr int boxSides = 4;

typedef struct
{
    css_length width; /* as written: 0 pixels are used while it is not shown */
    SDL_Color color;
    bool shown;      /* false for the styles none and hidden */
    bool colored;    /* false: in the text colour of the element */
} css_border;

/* maxHeight and borderRadius are read from the stylesheet but not used yet; position only
   for what is hidden too, see addContent() in src/html/layout_tree.c. */
typedef struct css_styles
{
    SDL_Color background;
    SDL_Color color;
    css_length marginleft;
    css_length marginright;
    css_length margintop;
    css_length marginbottom;
    css_length paddingleft;
    css_length paddingright;
    css_length paddingtop;
    css_length paddingbottom;
    css_length width;
    css_length height;
    css_length maxWidth;
    css_length maxHeight;
    css_length minWidth;
    css_length minHeight;
    bool borderBox; /* box-sizing: width and height include the padding */
    bool fitContent;
    css_length fontsize;
    css_length fontweight;
    css_length lineheight;
    css_length letterSpacing;
    css_length textalign;
    css_length borderRadius;
    css_border border[boxSides]; /* by box_side */
    bool framed; /* gets a thin frame, taking no space, in place of what is not shown */
    int zindex;
    display_outer displayOuter;
    display_inner displayInner;
    css_length rowGap;
    css_length columnGap;
    justify_content justifyContent;
    bool flexDirection;
    bool flexWrap;
    align_items alignItems;
    align_items justifyItems; /* these three in a grid only */
    align_items alignSelf;
    align_items justifySelf;
    grid_lines gridLines[gridAxes]; /* by grid_axis */
    grid_axis gridFlow; /* what is added when the grid is full */
    double flexGrow;
    double flexShrink;
    css_length flexBasis;
    css_font_family fontFamily;
    css_position position;
    css_length translateX; /* transform: a percentage is of the box itself */
    css_length translateY;
    bool hidden;
    bool underline;
    css_length underlineOffset; /* below the baseline; auto: where the font says */
    bool marker; /* a summary starts with its triangle */
    double opacity;
    bool clipsOverflow; /* overflow, overflow-x or overflow-y: hidden or clip, on this box itself */
} css_styles;

typedef struct dom_node dom_node;

/* One matched rule's declarations, borrowed from the stylesheet text. */
typedef struct css_content_node
{
    const char* content;
    unsigned specificity; /* css_rule's own, include/css/selectors.h */
    int len;
    struct css_content_node* next;
} css_content_node;

typedef struct css_style_node{
    dom_node* node;
    char* normalizedCSS;
    struct css_style_node* next;
} css_style_node;

void parse_css(dom_node *DOM, css_font_cache *fontCache);
void parse_style(dom_node *tag, css_font_cache *fontCache);
int parse_int(char *str, int start, int end);
void parse_color(char *str, int start, int end, int *r, int *g, int *b, int *a);
void parse_rgb(char *str, int start, int end, int *r, int *g, int *b);

