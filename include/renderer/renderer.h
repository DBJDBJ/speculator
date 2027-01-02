#pragma once

#include <stdio.h>
#include <string.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL2_gfxPrimitives.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

#include "renderer/assets.h"

constexpr int iconPathSize = 30;

typedef struct image_elms{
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
    bool r1;
    bool r2;
    bool r3;
    bool r4;
    bool r5;
    bool r6;
    bool r7;
    bool r8;
    bool r9;
    bool r10;
} image_elms;

/* Same shape as image_elms, for the instances that hold icons rather
   than literal UI text: each idN is an asset_image_id_t (assets.h)
   instead of a path string, looked up through assets_image_texture()
   instead of IMG_Load(path) --
   architecture/feasible/application/embeded_assets/embeded_assets.md. */
typedef struct icon_elms{
    asset_image_id_t id1;
    asset_image_id_t id2;
    asset_image_id_t id3;
    asset_image_id_t id4;
    asset_image_id_t id5;
    asset_image_id_t id6;
    asset_image_id_t id7;
    asset_image_id_t id8;
    asset_image_id_t id9;
    asset_image_id_t id10;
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
    bool r1;
    bool r2;
    bool r3;
    bool r4;
    bool r5;
    bool r6;
    bool r7;
    bool r8;
    bool r9;
    bool r10;
} icon_elms;

typedef struct tab_t tab_t;
typedef struct page_t page_t;

/* The SDL window and the renderer drawn into it -- together, since one
   cannot exist without the other (SDL_CreateRenderer takes the window).
   Touched by the main thread only: no SDL_RenderXxx/SDL_CreateWindow/...
   call is thread-safe, and nothing here is reached from a background
   thread -- a page load only ever builds the DOM/layout (src/browser/
   tabs.c's load_tab), never renders. renderer_instance() checks this on
   every call, in debug builds only, against the thread that made the
   first call -- the same discipline tab_bar_instance() (browser/
   tabbar.h) uses, for the same reason: a global reachable from anywhere
   is still worth a real guard, not just a comment, even where nothing
   reaches it from another thread today. Both fields are null until
   init_renderer() has run. */
typedef struct renderer_t
{
    SDL_Window *window;
    SDL_Renderer *renderer;
} renderer_t;

/* The one renderer_t in the process -- see this header's own doc
   comment, just above the struct, for why it is guarded the way it is. */
[[nodiscard]] renderer_t *renderer_instance(void);

extern _Atomic int WINDOW_W;
extern _Atomic int WINDOW_H;
extern int BORDER_HEIGHT;
extern int BORDER_PADDING;
extern int BORDER_ICON_H;
extern int TAB_WIDTH;
extern int FAVICON_WIDTH;
extern int MENU_BUTTON_WIDTH;

extern TTF_Font* chrome_font_regular;
extern TTF_Font* chrome_font_bold;
/* The files chrome_font_regular/chrome_font_bold were opened from, kept so other threads
   (src/html/parser.c's update_title, src/html/inline_layout.c's open_page_font for
   FONT_DEFAULT) can open their own handle on the same faces instead of sharing these
   across threads -- see dbj_ttf_lock below. */
extern char chrome_font_path[256];
extern char chrome_font_bold_path[256];

/* Guards every SDL_ttf call (TTF_OpenFont/TTF_CloseFont/TTF_RenderUTF8_Blended/
   TTF_FontHeight/...) across the whole program: SDL_ttf/FreeType is not
   safe to call from more than one thread at a time, and each tab's page
   load runs on its own background thread (src/browser/tabs.c's load_tab,
   via create_dom -> buildDOM/build_topology) alongside whatever the main
   thread renders every frame. Not recursive: a function holding it must
   not call another function that takes it. */
void dbj_ttf_lock(void);
void dbj_ttf_unlock(void);


extern icon_elms border_icons;
extern icon_elms search_icons;


extern SDL_Color tab_fg;

extern bool SHOW_SETTINGS_MENU;
extern int hoveredSettingsRow;

[[nodiscard]] bool init_renderer(void);
void shutdown_renderer(void);
void update_window_size(void);
void draw_border(int tab_offset);
void draw_search_bar(void);
void draw_status_bar(void);
/* Sets the message drawn in the status bar's wider, right-hand region.
   message nullptr or "" clears it back to the default:
   SPECULATOR_COPYRIGHT. isWarning picks the text colour (the same red
   used for low heap headroom) over the normal foreground. */
void set_status_message(const char *message, bool isWarning);
/* Shows message for a few seconds in the same place, whenever there is no
   message from set_status_message. For the outcome of what the user just did. */
void show_status_notice(const char *message, bool isWarning);
/* Outranks both set_status_message and show_status_notice -- for a prompt that has to
   stay up until the key_down() handling it answers the question clears it back with
   nullptr/"", not leave it to fade or be overwritten by the next update_tab_loads(). Not a
   warning: always drawn in the normal foreground colour. */
void set_status_prompt(const char *message);
/* True while a show_status_notice() message is still within its few seconds --
   the event-driven main loop keeps waking at its own pace for just that long,
   architecture/feasible/application/application_structure/application_structure.md. */
[[nodiscard]] bool status_notice_active(void);
void render_page(tab_t* tab);
[[nodiscard]] bool vertical_scrollbar_rect(const page_t *page, SDL_Rect *thumbOut);
void draw_vertical_scrollbar(const page_t *page);
void render_setting(void);
[[nodiscard]] int settings_row_height(void);
[[nodiscard]] SDL_Rect settings_menu_rect(void);
[[nodiscard]] SDL_Rect address_bar_rect(void);
[[nodiscard]] int address_text_start_x(void);
/* Byte offset into text (search_bar_instance()'s own text) closest to
   clickX -- browser/events.c's mouse_down uses this to place the
   cursor where the user clicked instead of always at the end. */
[[nodiscard]] int address_cursor_from_x(char *text, int clickX);
[[nodiscard]] char *suggestion_at(int x, int y);
[[nodiscard]] size_t suggestion_count(void);
[[nodiscard]] char *suggestion_text_at(int index);

