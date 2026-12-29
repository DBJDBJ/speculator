#ifndef BROWSER_TABS_H
#define BROWSER_TABS_H

#include "html/layout.h"

typedef struct dom_node dom_node;
typedef struct css_rule css_rule;
typedef struct css_media css_media;
typedef struct css_font_face css_font_face;

typedef struct css_style_node css_style_node;
typedef struct TabLoad TabLoad;
typedef struct PictureLoad PictureLoad;
typedef struct FontFaceLoad FontFaceLoad;

typedef enum{
    TAB_UNINITIALIZED,
    TAB_LOADING,
    TAB_READY
} TAB_STATE;

typedef struct Tab{
    TAB_STATE state;
    TabLoad *load;
    PictureLoad *pictures; /* those still to come; nullptr when none are */
    FontFaceLoad *fontFaceLoad; /* the @font-face fetch still in flight; nullptr when none is */
    int scrollY;
    int MAXHEIGHT;
    char* src;
    SDL_Surface *titleSurface;
    SDL_Texture *titleTexture;
    SDL_Texture *logoTexture;
    css_style_node* stylenodes;
    struct Tab* next;
    struct Tab* prev;
    const dom_node* hoveredLink; /* the <a href> under the mouse, or nullptr */
    SDL_Rect hoveredRect;        /* the part of it under the mouse, on the screen */
    dom_node* hoveredDetails;    /* the <details> whose summary is under the mouse, or nullptr */
    char* source; /* the text of the page, which DOM points into */
    dom_node* DOM;
    css_rule* CSOM;
    css_media* media;  /* the conditions of rules in CSOM */
    css_font_face* fontFaces; /* this page's own @font-face rules */
    int fittedWidth;   /* the window size the page is styled and laid out for */
    int fittedHeight;
    layout_node* LAYOUT;
    layout_node* layoutAllocations;
    char** backStack;
    int backCount;
    int backCap;
    char** forwardStack;
    int forwardCount;
    int forwardCap;
    int bookmarked;
    css_font_cache fontCache; /* fontconfig matches for this page's font-family values --
                            architecture/feasible/application/fonts_solution/fonts_solution.md */
} Tab;

extern Tab *tabHead;
extern Tab *tabTail;
extern Tab *currentTab;
extern Tab *hoveredCloseTab;
extern int tabOffset;

void addTab(const char *title, const char *logoSrc);
void closeTab(Tab *tab);
void clearTabs(void);
void updateTabLoads(void);
void startTabLoad(Tab *tab);
void navigateTab(Tab *tab, char *url);
void goBackTab(Tab *tab);
void goForwardTab(Tab *tab);
void reloadTab(Tab *tab);
int maxTabOffset(void);

/* The on-screen width this tab's box should occupy in the tab bar: just
   enough for its favicon, close button and however much of its title fits,
   clamped to TAB_WIDTH. Shared by src/renderer/tab_bar.c (drawing) and
   src/browser/events.c (hit-testing) so both agree on where each tab sits. */
int tabWidth(const Tab *tab);

#endif
