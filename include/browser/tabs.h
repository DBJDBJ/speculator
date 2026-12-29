#pragma once

#include "html/layout.h"

typedef struct dom_node dom_node;
typedef struct css_rule css_rule;
typedef struct css_media css_media;
typedef struct css_font_face css_font_face;

typedef struct css_style_node css_style_node;
typedef struct tab_load tab_load;
typedef struct picture_load picture_load;
typedef struct font_face_load font_face_load;

typedef enum : unsigned char{
    TAB_UNINITIALIZED,
    TAB_LOADING,
    TAB_READY
} tab_state_t;

typedef struct tab_t{
    tab_state_t state;
    tab_load *load;
    picture_load *pictures; /* those still to come; nullptr when none are */
    font_face_load *fontFaceLoad; /* the @font-face fetch still in flight; nullptr when none is */
    int scrollY;
    int MAXHEIGHT;
    char* src;
    SDL_Surface *titleSurface;
    SDL_Texture *titleTexture;
    SDL_Texture *logoTexture;
    css_style_node* stylenodes;
    struct tab_t* next;
    struct tab_t* prev;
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
    bool bookmarked;
    css_font_cache fontCache; /* fontconfig matches for this page's font-family values --
                            architecture/feasible/application/fonts_solution/fonts_solution.md */
} tab_t;

extern tab_t *tab_head;
extern tab_t *tab_tail;
extern tab_t *current_tab;
extern tab_t *hovered_close_tab;
extern int tab_offset;

void add_tab(const char *title, const char *logoSrc);
void close_tab(tab_t *tab);
void clear_tabs(void);
void update_tab_loads(void);
void start_tab_load(tab_t *tab);
void navigate_tab(tab_t *tab, char *url);
void go_back_tab(tab_t *tab);
void go_forward_tab(tab_t *tab);
void reload_tab(tab_t *tab);
[[nodiscard]] int max_tab_offset(void);

/* The on-screen width this tab's box should occupy in the tab bar: just
   enough for its favicon, close button and however much of its title fits,
   clamped to TAB_WIDTH. Shared by src/renderer/tab_bar.c (drawing) and
   src/browser/events.c (hit-testing) so both agree on where each tab sits. */
[[nodiscard]] int tab_width(const tab_t *tab);

