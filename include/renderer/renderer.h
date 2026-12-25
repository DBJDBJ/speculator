#ifndef RENDERER_H
#define RENDERER_H

#include <stdio.h>
#include <string.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL2_gfxPrimitives.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

constexpr int iconPathSize = 30;

typedef struct ImageElms{
    char src1[iconPathSize];
    char src2[iconPathSize];
    char src3[iconPathSize];
    char src4[iconPathSize];
    char src5[iconPathSize];
    char src6[iconPathSize];
    char src7[iconPathSize];
    char src8[iconPathSize];
    char src9[iconPathSize];
    char src10[iconPathSize];
    SDL_Texture* t1;
    SDL_Texture* t2;
    SDL_Texture* t3;
    SDL_Texture* t4;
    SDL_Texture* t5;
    SDL_Texture* t6;
    SDL_Texture* t7;
    SDL_Texture* t8;
    SDL_Texture* t9;
    SDL_Texture* t10;
    int r1;
    int r2;
    int r3;
    int r4;
    int r5;
    int r6;
    int r7;
    int r8;
    int r9;
    int r10;
} ImageElms;

typedef struct{
    int r1;
    int selected;
    int dth;
    int dtw;
    int th;
    int tw;
    /* Byte offset into text where the next insert/backspace/arrow-key
       acts, 0..strlen(text). Kept in range by whoever changes text or
       moves it: clamped in place, never validated on read. */
    int cursor;
    char* text;
    char* defaultText;
    SDL_Texture* t1;
    SDL_Texture* t2;
} SearchBar;

typedef struct Tab Tab;

extern SDL_Window* window;
extern SDL_Renderer* renderer;

extern _Atomic int WINDOW_W;
extern _Atomic int WINDOW_H;
extern int BORDER_HEIGHT;
extern int BORDER_PADDING;
extern int BORDER_ICON_H;
extern int TAB_WIDTH;
extern int FAVICON_WIDTH;
extern int MENU_BUTTON_WIDTH;

extern TTF_Font* poppins_regular;
extern TTF_Font* poppins_bold;

/* Guards every SDL_ttf call (TTF_OpenFont/TTF_CloseFont/TTF_RenderUTF8_Blended/
   TTF_FontHeight/...) across the whole program: SDL_ttf/FreeType is not
   safe to call from more than one thread at a time, and each tab's page
   load runs on its own background thread (src/browser/tabs.c's loadTab,
   via createDOM -> buildDOM/buildLayout) alongside whatever the main
   thread renders every frame. Not recursive: a function holding it must
   not call another function that takes it. */
void dbj_ttf_lock(void);
void dbj_ttf_unlock(void);


extern ImageElms borderIcons;
extern ImageElms searchIcons;
extern SearchBar searchBar;


extern SDL_Color tab_fg;

extern int SHOW_SETTINGS_MENU;
extern int hoveredSettingsRow;
extern int SHOW_SEARCH_SUGGESTION;
extern int selectedSuggestion;

int initRenderer(void);
void shutdownRenderer(void);
void updateWindowSize(void);
void drawBorder(Tab* tabHead, int tabOffset);
void drawSearchBar(void);
void drawStatusBar(void);
/* Sets the message drawn in the status bar's wider, right-hand region.
   message nullptr or "" clears it back to the default: speculator.ini's
   speculator_copyright. isWarning picks the text colour (the same red
   used for low heap headroom) over the normal foreground. */
void setStatusMessage(const char *message, bool isWarning);
void renderPage(Tab* tab);
int verticalScrollbarRect(const Tab *tab, SDL_Rect *thumbOut);
void drawVerticalScrollbar(const Tab *tab);
void renderSetting(void);
int settingsRowHeight(void);
SDL_Rect settingsMenuRect(void);
SDL_Rect addressBarRect(void);
int addressTextStartX(void);
/* Byte offset into text (searchBar.text) closest to clickX -- browser/
   events.c's mouseDown uses this to place the cursor where the user
   clicked instead of always at the end. */
int addressCursorFromX(char *text, int clickX);
char *suggestionAt(int x, int y);
size_t suggestionCount(void);
char *suggestionTextAt(int index);

#endif
