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

    tab->hoveredElement = nullptr;
    renderLayout(tab->LAYOUT, tab);
    drawVerticalScrollbar(tab);

    LayoutNode *element = tab->hoveredElement;
    int hoveringLink = element && element->tag->element.html.enum_ == HTML_ELEMENT_A;
    setLinkCursor(hoveringLink);

    if (hoveringLink)
    {
        SDL_Rect rect = element->layout.r;
        rect.y -= tab->scrollY - 2 * BORDER_HEIGHT;
        SDL_SetRenderDrawColor(renderer, 80, 110, 230, 255);
        SDL_RenderDrawRect(renderer, &rect);
    }
}
