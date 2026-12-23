#ifndef BROWSER_TABS_H
#define BROWSER_TABS_H

#include "HTML/layout.h"

#include <dbj_tlsf_pool.h>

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
    dbj_tlsf_pool pool;
    void* poolBlock;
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

#endif
