#ifndef BROWSER_TABS_H
#define BROWSER_TABS_H

#include "HTML/layout.h"

typedef struct TagNode TagNode;
typedef struct CSSBlockNode CSSBlockNode;

typedef struct StyleNode StyleNode;
typedef struct TabLoad TabLoad;

typedef enum{
    TAB_UNINITIALIZED,
    TAB_LOADING,
    TAB_READY
} TAB_STATE;

typedef struct Tab{
    TAB_STATE state;
    TabLoad *load;
    int scrollY;
    int MAXHEIGHT;
    SDL_Color faviconColor;
    char* src;
    SDL_Surface *titleSurface;
    SDL_Texture *titleTexture;
    SDL_Texture *logoTexture;
    StyleNode* stylenodes;
    struct Tab* next;
    struct Tab* prev;
    LayoutNode* hoveredElement;
    TagNode* DOM;
    CSSBlockNode* CSOM;
    LayoutNode* LAYOUT;
    LayoutNode* layoutAllocations;
    char** backStack;
    int backCount;
    int backCap;
    char** forwardStack;
    int forwardCount;
    int forwardCap;
    int bookmarked;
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
