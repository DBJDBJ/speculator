#ifndef CSS_PARSER_H
#define CSS_PARSER_H

#include <SDL2/SDL.h>
#include <SDL2/SDL2_gfxPrimitives.h>

typedef enum {
    DISPLAY_OUTER_BLOCK,
    DISPLAY_OUTER_INLINE,
    DISPLAY_OUTER_RUN_IN,
    DISPLAY_OUTER_NONE
} DisplayOuter;

typedef enum {
    DISPLAY_INNER_FLOW,
    DISPLAY_INNER_FLOW_ROOT,
    DISPLAY_INNER_FLEX,
    DISPLAY_INNER_GRID,
    DISPLAY_INNER_TABLE,
    DISPLAY_INNER_RUBY
} DisplayInner;

typedef enum {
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
} CSSUnit;

/* What a calc() comes to: this many of each unit, added up. */
typedef struct css_calc
{
    float px, percent, vw, vh, em, rem;
} css_calc;

/* Tagged by unit: calc for CSS_CALC, value for all the others. */
typedef struct CSSLength{
    CSSUnit unit;
    union
    {
        double value;
        css_calc calc;
    };
} CSSLength;

static inline CSSLength makeCSSLength(double value, CSSUnit unit)
{
    return (CSSLength){.unit = unit, .value = value};
}

static inline int cssLengthIsAuto(CSSLength length)
{
    return length.unit == CSS_AUTO;
}

static inline double cssLengthToPixels(CSSLength length, double percentageBasis,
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

typedef enum
{
    JUSTIFY_START,
    JUSTIFY_CENTER,
    JUSTIFY_END,
    JUSTIFY_SPACE_BETWEEN,
    JUSTIFY_SPACE_AROUND,
    JUSTIFY_SPACE_EVENLY
} JustifyContent;

typedef enum
{
    ALIGN_STRETCH,
    ALIGN_START, /* baseline too, for now */
    ALIGN_CENTER,
    ALIGN_END,
    ALIGN_AUTO /* for one item: as the box around it says */
} AlignItems;

typedef enum
{
    GRID_COLUMNS,
    GRID_ROWS
} GridAxis;

constexpr int gridAxes = 2;

typedef enum
{
    GRID_LINE_AUTO,
    GRID_LINE_NUMBER, /* the first line is 1 */
    GRID_LINE_SPAN    /* this many columns or rows */
} GridLineKind;

typedef struct
{
    GridLineKind kind;
    int number;
} GridLine;

/* Where an item is asked to start and end, along one axis of the grid. */
typedef struct
{
    GridLine start, end;
} GridLines;

typedef enum
{
    POSITION_STATIC,
    POSITION_RELATIVE,
    POSITION_ABSOLUTE,
    POSITION_FIXED,
    POSITION_STICKY
} Position;

typedef struct css_font_face css_font_face;

/* The bundled fonts page text can use, a font fontconfig matched on this machine, or one the
   page fetched itself with @font-face -- see
   architecture/feasible/application/fonts_solution/fonts_solution.md. */
typedef enum
{
    FONT_POPPINS, /* also when a page names no font, or none of these, and no system match */
    FONT_UBUNTU,
    FONT_SYSTEM,  /* systemFontPath below points into the page's Tab.fontCache */
    FONT_FACE     /* face below points into the page's Tab.fontFaces, bytes already fetched */
} FontFamilyTag;

typedef struct
{
    FontFamilyTag tag;
    union
    {
        const char *systemFontPath;  /* tag == FONT_SYSTEM */
        const css_font_face *face;   /* tag == FONT_FACE */
    };
} FontFamily;

/* One font-family value fontconfig has resolved for this page, and the file it resolved to
   (empty: looked up, no system match found). Up to systemFontCacheMax distinct values per
   page; past that, later ones fall back to a bundled font rather than grow the cache. */
constexpr int systemFontCacheMax = 16;

typedef struct
{
    char family[64];
    char path[256];
} SystemFontMatch;

typedef struct
{
    SystemFontMatch entries[systemFontCacheMax];
    int count;
    /* This page's own @font-face rules, set fresh before every parseCSS() call -- checked
       before a fontconfig match, so an author's declared font outranks a system guess. Not
       owned here: Tab.fontFaces owns the list. */
    css_font_face *fontFaces;
} FontCache;

typedef enum
{
    SIDE_TOP,
    SIDE_RIGHT,
    SIDE_BOTTOM,
    SIDE_LEFT
} BoxSide;

constexpr int boxSides = 4;

typedef struct
{
    CSSLength width; /* as written: 0 pixels are used while it is not shown */
    SDL_Color color;
    bool shown;      /* false for the styles none and hidden */
    bool colored;    /* false: in the text colour of the element */
} Border;

/* maxHeight and borderRadius are read from the stylesheet but not used yet; position only
   for what is hidden too, see addContent() in src/HTML/layout_tree.c. */
typedef struct Styles
{
    SDL_Color background;
    SDL_Color color;
    CSSLength marginleft;
    CSSLength marginright;
    CSSLength margintop;
    CSSLength marginbottom;
    CSSLength paddingleft;
    CSSLength paddingright;
    CSSLength paddingtop;
    CSSLength paddingbottom;
    CSSLength width;
    CSSLength height;
    CSSLength maxWidth;
    CSSLength maxHeight;
    CSSLength minHeight;
    bool borderBox; /* box-sizing: width and height include the padding */
    int fitContent;
    CSSLength fontsize;
    CSSLength fontweight;
    CSSLength lineheight;
    CSSLength letterSpacing;
    CSSLength textalign;
    CSSLength borderRadius;
    Border border[boxSides]; /* by BoxSide */
    bool framed; /* gets a thin frame, taking no space, in place of what is not shown */
    int zindex;
    DisplayOuter displayOuter;
    DisplayInner displayInner;
    CSSLength rowGap;
    CSSLength columnGap;
    JustifyContent justifyContent;
    int flexDirection;
    int flexWrap;
    AlignItems alignItems;
    AlignItems justifyItems; /* these three in a grid only */
    AlignItems alignSelf;
    AlignItems justifySelf;
    GridLines gridLines[gridAxes]; /* by GridAxis */
    GridAxis gridFlow; /* what is added when the grid is full */
    double flexGrow;
    double flexShrink;
    CSSLength flexBasis;
    FontFamily fontFamily;
    Position position;
    CSSLength translateX; /* transform: a percentage is of the box itself */
    CSSLength translateY;
    bool hidden;
    bool underline;
    CSSLength underlineOffset; /* below the baseline; auto: where the font says */
    bool marker; /* a summary starts with its triangle */
    double opacity;
} Styles;

typedef struct dom_node dom_node;

/* One matched rule's declarations, borrowed from the stylesheet text. */
typedef struct ContentNode
{
    const char* content;
    unsigned specificity; /* css_rule's own, include/CSS/selectors.h */
    int len;
    struct ContentNode* next;
} ContentNode;

typedef struct StyleNode{
    dom_node* node;
    char* normalizedCSS;
    struct StyleNode* next;
} StyleNode;

void parseCSS(dom_node *DOM, FontCache *fontCache);
void parseStyle(dom_node *tag, FontCache *fontCache);
int parseInt(char *str, int start, int end);
void parseColor(char *str, int start, int end, int *r, int *g, int *b, int *a);
void parseRGB(char *str, int start, int end, int *r, int *g, int *b);

#endif
