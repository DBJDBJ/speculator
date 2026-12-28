#ifndef HTML_LAYOUT_H
#define HTML_LAYOUT_H

#include "CSS/parser.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL2_gfxPrimitives.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

typedef struct Tab Tab;
typedef struct dom_node dom_node;

typedef struct{
    double x;
    double y;
    double w;
    double h;
    SDL_Rect r;
} Layout;

typedef struct LayoutNode LayoutNode;

/* One word of a text node. The last one has no letters when the text ends in white
   space: it only carries that space. */
typedef struct Text{
    SDL_Surface* s;
    SDL_Texture* t;
    char* content;
    int width;
    int height;
    double advance;     /* what it takes up on its line: width, or more with letter-spacing */
    int ascent;         /* from the top of the picture down to the baseline */
    double spaceBefore; /* width of the white space before the word; 0 for none */
    struct Text* next;
} Text;

/* A word, an inline box or a line break, placed on a line. */
typedef struct PositionedWord
{
    LayoutNode *node;
    Text *word;         /* for LAYOUT_TEXT only */
    Layout layout;
    double spaceBefore; /* dropped at the start of a line */
    bool breakBefore;   /* a new line may start here */
    struct PositionedWord *next;
} PositionedWord;

typedef struct LineNode
{
    PositionedWord* text;
    PositionedWord* lastWord;
    struct LineNode* next;
    double width;
    double baseline;
} LineNode;

typedef enum
{
    LAYOUT_BOX,  /* an element with a box of its own */
    LAYOUT_RUN,  /* a stretch of inline content; its children are what is on its lines,
                    in order: texts, breaks, markers, and boxes such as images */
    LAYOUT_TEXT,
    LAYOUT_BREAK,
    LAYOUT_MARKER /* the triangle of a summary, which is its tag */
} LayoutType;

/* The columns, or the rows, of a grid that an item takes up. */
typedef struct
{
    int first; /* from 0 */
    int count;
} GridSpan;

struct LayoutNode{
    Layout layout;
    dom_node* tag;       /* nullptr for LAYOUT_RUN */
    LayoutType type;
    double measuredWidth; /* as wide as its content, in a flex box this wide inside: */
    double measuredIn;
    bool measured;       /* the two above hold for this layout of the page */
    double settledWidth; /* given this width by a flex box, it is this tall by itself: */
    double settledHeight;
    bool settled;        /* the two above hold for this layout of the page */
    bool outdated;       /* its size is known, but what is in it is not in place yet */
    bool startsLine;     /* first of its line in a flex box that wraps */
    GridSpan area[gridAxes]; /* in a grid: its place, by GridAxis */
    double areaWidth;
    int tracks[gridAxes]; /* of a grid box: how many columns and rows; 0 until it is laid out */
    struct LineNode* lines;
    struct LineNode* lastLine;
    struct LayoutNode* next;
    struct LayoutNode* parent;
    struct LayoutNode* child;
    struct LayoutNode* lastChild;
    struct LayoutNode* nextAllocation;
};

void buildLayout(Tab *tab);
/* Lays out the page again, for instance after the window changed size. */
void layoutPage(Tab *tab);
void freeLayout(LayoutNode *nodes);
void clearLayoutLines(LayoutNode *node);
void BFCLayout(LayoutNode *root, double x, double y, double *w, double *h, int fitContent, int onlyOne);
void printLayoutTree(LayoutNode* root, int off);
/* Whether tag, a details, shows more than its summary. */
bool isOpen(const dom_node *tag);
/* The details that a click on tag opens or closes; nullptr unless tag is its summary. */
dom_node *detailsOf(const dom_node *tag);
void toggleDetails(Tab *tab, dom_node *details);
void freeText(Text *text);
/* After styling a page again: frees the texts in root's tree that now look different, so
   that layout renders them again. */
void dropStaleTexts(dom_node *root);
void renderLayout(LayoutNode *root, Tab *tab);
/* The background of html, or else of body, behind everything. */
void renderPageBackground(const Tab *tab);

#endif
