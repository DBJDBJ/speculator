#include "renderer/renderer.h"
#include "browser/tabs.h"
#include "browser/page.h"
#include "html/parser.h"
#include "html/dom_node.h"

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

void render_page(tab_t *tab)
{
    if (!tab || !tab->titleTexture)
        return;

    start_tab_load(tab);
    if (tab->state != TAB_READY)
        return;

    page_t *page = tab->page; /* non-nullptr: TAB_READY only once a page exists */
    page->fit(page);
    page->hoveredLink = nullptr;
    page->hoveredDetails = nullptr;
    page->render_background(page);
    page->render(page->LAYOUT, page);
    page->draw_scrollbar(page);

    set_link_cursor(page->hoveredLink || page->hoveredDetails);
    if (page->hoveredLink)
    {
        SDL_SetRenderDrawColor(renderer, 80, 110, 230, 255);
        SDL_RenderDrawRect(renderer, &page->hoveredRect);
    }
}
