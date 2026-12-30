#pragma once

#include <SDL2/SDL.h>

typedef struct page_t page_t; /* browser/page.h -- a tab only ever holds a pointer to one */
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
    char* src;
    SDL_Texture *titleTexture;
    SDL_Texture *logoTexture;
    page_t *page; /* nullptr until this tab's load finishes */
    char** backStack;
    int backCount;
    int backCap;
    char** forwardStack;
    int forwardCount;
    int forwardCap;
    bool bookmarked;
    bool free; /* true: this array slot holds no tab -- see browser/app_t.h's tab_array_t */
} tab_t;

extern tab_t *hovered_close_tab;
extern int tab_offset;

void clear_tabs(void);
void update_tab_loads(void);
void start_tab_load(tab_t *tab);
void navigate_tab(tab_t *tab, char *url);
void go_back_tab(tab_t *tab);
void go_forward_tab(tab_t *tab);
void reload_tab(tab_t *tab);

/* Releases everything tab owns (page, history, textures, in-flight load) --
   called only by browser/app_t.c's tab_array_remove, which also marks
   the array slot free; call close_tab() to close a tab, never this directly. */
void tab_release(tab_t *tab);

/* Builds tab's title/logo textures, src and blank page_t, then marks it
   TAB_READY -- called only by browser/app_t.c's add_tab_impl, right after
   it hands back a free slot. false on any failure (nothing left half-built
   needs freeing: on failure tab is still free of everything but what
   succeeded before the failing step, and the caller's tab_array_remove
   releases that). */
[[nodiscard]] bool fill_new_tab(tab_t *tab, const char *title, const char *logoSrc);

/* The on-screen width this tab's box should occupy in the tab bar: just
   enough for its favicon, close button and however much of its title fits,
   clamped to TAB_WIDTH. Shared by src/renderer/tab_bar.c (drawing) and
   src/browser/events.c (hit-testing) so both agree on where each tab sits. */
[[nodiscard]] int tab_width(const tab_t *tab);
