#ifndef HTML_LAYOUT_H
#define HTML_LAYOUT_H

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
                    in order: texts, breaks, and boxes such as images */
    LAYOUT_TEXT,
    LAYOUT_BREAK
} LayoutType;

struct LayoutNode{
    Layout layout;
    dom_node* tag;       /* nullptr for LAYOUT_RUN */
    LayoutType type;
    struct LineNode* lines;
    struct LineNode* lastLine;
    struct LayoutNode* next;
    struct LayoutNode* parent;
    struct LayoutNode* child;
    struct LayoutNode* lastChild;
    struct LayoutNode* nextAllocation;
};

void buildLayout(Tab *tab);
void freeLayout(LayoutNode *nodes);
void clearLayoutLines(LayoutNode *node);
void BFCLayout(LayoutNode *root, double x, double y, double *w, double *h, int fitContent, int onlyOne);
void printLayoutTree(LayoutNode* root, int off);
void freeText(Text *text);
void renderLayout(LayoutNode *root, Tab *tab);

#endif
