#pragma once

#include "css/parser.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL2_gfxPrimitives.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

typedef struct page_t page_t;
typedef struct dom_node dom_node;

typedef struct{
    double x;
    double y;
    double w;
    double h;
    SDL_Rect r;
} layout_rect;

typedef struct layout_node layout_node;

/* One word of a text node. The last one has no letters when the text ends in white
   space: it only carries that space. */
typedef struct text_word{
    SDL_Surface* s;
    SDL_Texture* t;
    char* content;
    int width;
    int height;
    double advance;     /* what it takes up on its line: width, or more with letter-spacing */
    int ascent;         /* from the top of the picture down to the baseline */
    double spaceBefore; /* width of the white space before the word; 0 for none */
    struct text_word* next;
} text_word;

/* A word, an inline box or a line break, placed on a line. */
typedef struct positioned_word
{
    layout_node *node;
    text_word *word;         /* for LAYOUT_TEXT only */
    layout_rect layout;
    double spaceBefore; /* dropped at the start of a line */
    bool breakBefore;   /* a new line may start here */
    struct positioned_word *next;
} positioned_word;

typedef struct text_line_node
{
    positioned_word* text;
    positioned_word* lastWord;
    struct text_line_node* next;
    double width;
    double baseline;
} text_line_node;

typedef enum : unsigned char
{
    LAYOUT_BOX,  /* an element with a box of its own */
    LAYOUT_RUN,  /* a stretch of inline content; its children are what is on its lines,
                    in order: texts, breaks, markers, and boxes such as images */
    LAYOUT_TEXT,
    LAYOUT_BREAK,
    LAYOUT_MARKER /* the triangle of a summary, which is its tag */
} layout_type;

typedef enum : unsigned char
{
    PARENT_ORDINARY,          /* sized by an ordinary block parent */
    PARENT_FLEX_GRID_ITEM     /* sized by a flex or grid parent, directly */
} layout_parent_relation;

typedef enum : unsigned char
{
    TEXT_LINE_OWNS,            /* owns the line(s) of text beneath it */
    TEXT_LINE_CONTENT,         /* is content placed on another node's line */
    TEXT_LINE_NONE             /* neither -- an ordinary block box with block children */
} layout_text_line_relation;

typedef enum : unsigned char
{
    BEHAVIOR_BOX_ORDINARY_NONE,
    BEHAVIOR_BOX_FLEXGRID_NONE,
    BEHAVIOR_BOX_TEXT_LINE_CONTENT,
    BEHAVIOR_TEXTRUN_ORDINARY_OWNS,
    BEHAVIOR_TEXTRUN_FLEXGRID_OWNS,
    BEHAVIOR_PLAINTEXT_TEXT_LINE_CONTENT,
    BEHAVIOR_LINEBREAK_TEXT_LINE_CONTENT,
    BEHAVIOR_LISTMARKER_TEXT_LINE_CONTENT
} layout_behavior;

/* identity decides which of parent/line actually vary; where only one value is ever
   possible for an identity, that identity's case does not ask for the other argument. */
[[nodiscard]] layout_behavior make_behavior(layout_type identity, layout_parent_relation parent, layout_text_line_relation line);

/* The columns, or the rows, of a grid that an item takes up. */
typedef struct
{
    int first; /* from 0 */
    int count;
} grid_span;

struct layout_node{
    /* Intrinsic to the HTML -- identity and tree shape, set once by
       build_topology() and never touched by compute_geometry(). */
    struct {
        dom_node* tag;       /* nullptr for LAYOUT_RUN */
        layout_type type;
        layout_behavior behavior; /* set once by make_behavior; read everywhere as the discriminant */
        struct layout_node* next;
        struct layout_node* parent;
        struct layout_node* child;
        struct layout_node* lastChild;
    } topology;
    /* Positions and dimensions added to topology, relative to the current
       window: the part compute_geometry() computes, and the only part a
       resize or a picture/font arriving ever changes. */
    struct {
        layout_rect rect;
        double measuredWidth; /* as wide as its content, in a flex box this wide inside: */
        double measuredIn;
        bool measured;       /* the two above hold for this layout of the page */
        double settledWidth; /* given this width by a flex box, it is this tall by itself: */
        double settledHeight;
        bool settled;        /* the two above hold for this layout of the page */
        bool outdated;       /* its size is known, but what is in it is not in place yet */
        bool startsLine;     /* first of its line in a flex box that wraps */
        double minContentWidth; /* the narrowest its own content can need, src/html/flex_layout.c */
        bool minContentKnown;   /* holds for this layout of the page */
        grid_span area[gridAxes]; /* in a grid: its place, by grid_axis */
        double areaWidth;
        int tracks[gridAxes]; /* of a grid box: how many columns and rows; 0 until it is laid out */
        struct text_line_node* textLines;
        struct text_line_node* lastTextLine;
    } geometry;
    struct layout_node* nextAllocation; /* allocation-tracking chain for free_layout(); reworking this
                                            around a dynamic arena is a later step, not this one */
};

/* Builds the layout tree from the DOM -- parent/child, identity, Behavior --
   the topology: intrinsic to the HTML, independent of the window's size.
   Leaves geometry to the caller: a fresh topology has none yet, so every
   caller takes compute_geometry() itself, explicitly, right after --
   never the other way around, and never taken on the caller's behalf
   here, so the two steps stay visible at each call site instead of one
   hiding inside the other. */
void build_topology(page_t *page);
/* Computes x/y/w/h over the existing layout tree, relative to the current
   window size -- the geometry: added to topology, not part of it, and the
   only half that changes on a plain resize or a picture/font arriving. */
void compute_geometry(page_t *page);
void free_layout(layout_node *nodes);
void clear_layout_lines(layout_node *node);
void bfc_layout(layout_node *root, double x, double y, double *w, double *h, bool fitContent, bool onlyOne);
void print_layout_tree(layout_node* root, int off);
/* Whether tag, a details, shows more than its summary. */
[[nodiscard]] bool is_open(const dom_node *tag);
/* The details that a click on tag opens or closes; nullptr unless tag is its summary. */
[[nodiscard]] dom_node *details_of(const dom_node *tag);
void toggle_details(page_t *page, dom_node *details);
void free_text(text_word *text);
/* After styling a page again: frees the texts in root's tree that now look different, so
   that layout renders them again. */
void drop_stale_texts(dom_node *root);
void render_layout(layout_node *root, page_t *page);
/* The background of html, or else of body, behind everything. */
void render_page_background(const page_t *page);
