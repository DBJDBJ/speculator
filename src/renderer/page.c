#include "renderer/renderer.h"
#include "renderer/page_view_tool.h"
#include "browser/app_t.h"
#include "html/parser.h"
#include "html/dom_node.h"
#include <dbj_log.h>
#include <dbj_required_compile_time.h>

static SDL_Cursor *handCursor = nullptr;
static SDL_Cursor *arrowCursor = nullptr;
static bool cursor_is_hand = false;

static void set_link_cursor(bool hovering)
{
    if (!handCursor)
        handCursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_HAND);
    if (!arrowCursor)
        arrowCursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_ARROW);

    if (hovering == cursor_is_hand)
        return;

    SDL_Cursor *next = hovering ? handCursor : arrowCursor;
    if (next)
        SDL_SetCursor(next);
    cursor_is_hand = hovering;
}

/* Shown centered on a tab that has never been navigated. Such a tab's
   src is still the empty string fill_new_tab() gave it, so
   start_tab_load() (browser/tabs.c) gives it an empty page and
   PAGE_READY at once, on the very first update_tab_loads() -- it never
   sits at PAGE_NONE by the time render_page() runs, so that is not
   what this checks for. browser/app.c no longer navigates the first
   "Home" tab to home_url at startup; the user reaches it by clicking
   the address bar's home icon (browser/events.c) instead. */
static void draw_empty_page_splash(void)
{
    SDL_Texture *splash = assets_image_texture(ASSET_IMAGE_SPLASH_TRANSPARENT);
    if (!splash)
        return;

    /* assets/speculator/speculator-transparent-splash.png is a known 1024x1024 square --
       shrunk to fit, no need to query its texture for that. */
    SDL_Rect viewport = {0, 2 * BORDER_HEIGHT, WINDOW_W, WINDOW_H - 2 * BORDER_HEIGHT};
    constexpr int splashMaxSize = 320;
    int size = splashMaxSize;
    if (size > viewport.w)
        size = viewport.w;
    if (size > viewport.h)
        size = viewport.h;

    SDL_Rect where = {
        viewport.x + (viewport.w - size) / 2, viewport.y + (viewport.h - size) / 2, size, size};
    SDL_RenderCopy(renderer_instance()->renderer, splash, nullptr, &where);
}

void render_page(tab_t *tab)
{
    page_view_tool_poll(); /* a background Save Page View As may have finished -- cheap when not */

    if (!tab)
        return;

    if (!tab->src || !tab->src[0])
    {
        draw_empty_page_splash();
        return;
    }

    if (!tab->titleTexture || tab->pageState != PAGE_READY)
        return;

    SDL_Renderer *renderer = renderer_instance()->renderer;

    page_t *page = page_of(tab); /* non-nullptr: PAGE_READY only once a page exists */
    /* Laid out already, in draw_frame() (src/browser/app.c), before any drawing this
       frame started -- not here, see item 2.2 of CATEGORIZATION_AND_ORDERING.md. */
    page->hoveredLink = nullptr;
    page->hoveredDetails = nullptr;
#if DBJ_DEBUG_BUILD
    /* Temporary, debug builds only: measuring item 2.4's paint cost, the same large page
       zoom will also repaint every step -- remove once that AADR has its numbers. */
    Uint64 paintStart = SDL_GetPerformanceCounter();
    page->render_background(page);
    page_view_paint(page);
    double paintMs = (double)(SDL_GetPerformanceCounter() - paintStart) * 1000.0
        / (double)SDL_GetPerformanceFrequency();
    DBJ_LOG("render_page: paint took %.2f ms", paintMs);
#else
    page->render_background(page);
    page_view_paint(page);
#endif

    /* Page View: the mouse is not in page coordinates while it paints several scaled
       columns -- any hover it left is meaningless, so neither the cursor nor the
       highlight box (drawn here, after scale/viewport are already restored to normal)
       would land on the right spot. */
    if (!page_view_tool_instance()->active)
    {
        set_link_cursor(page->hoveredLink || page->hoveredDetails);
        if (page->hoveredLink)
        {
            SDL_SetRenderDrawColor(renderer, 80, 110, 230, 255);
            SDL_RenderDrawRect(renderer, &page->hoveredRect);
        }
    }
}
