#include "renderer/renderer.h"
#include "browser/tabs.h"
#include "HTML/parser.h"
#include "HTML/dom_node.h"

static SDL_Cursor *handCursor = nullptr;
static SDL_Cursor *arrowCursor = nullptr;
static int cursorIsHand = 0;

static void setLinkCursor(int hovering)
{
    if (!handCursor)
        handCursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_HAND);
    if (!arrowCursor)
        arrowCursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_ARROW);

    if (hovering == cursorIsHand)
        return;

    SDL_Cursor *next = hovering ? handCursor : arrowCursor;
    if (next)
        SDL_SetCursor(next);
    cursorIsHand = hovering;
}

void renderPage(Tab *tab)
{
    if (!tab || !tab->titleTexture)
        return;

    startTabLoad(tab);
    if (tab->state != TAB_READY)
        return;

    fitPage(tab);
    tab->hoveredLink = nullptr;
    tab->hoveredDetails = nullptr;
    renderPageBackground(tab);
    renderLayout(tab->LAYOUT, tab);
    drawVerticalScrollbar(tab);

    setLinkCursor(tab->hoveredLink || tab->hoveredDetails);
    if (tab->hoveredLink)
    {
        SDL_SetRenderDrawColor(renderer, 80, 110, 230, 255);
        SDL_RenderDrawRect(renderer, &tab->hoveredRect);
    }
}
