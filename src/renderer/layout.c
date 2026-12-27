#include "HTML/formatting.h"
#include "HTML/dom_node.h"
#include "HTML/parser.h"
#include "browser/tabs.h"
#include "renderer/renderer.h"
#include "utils/mouse.h"

static void renderInlineLines(const LayoutNode *node, const Tab *tab)
{
    LineNode *line = node->lines;

    while (line)
    {
        PositionedWord *placement = line->text;

        while (placement)
        {
            Text *word = placement->word;
            if (!word->s && !word->t)
            {
                placement = placement->next;
                continue;
            }

            if (!word->t)
            {
                word->t = SDL_CreateTextureFromSurface(renderer, word->s);
                SDL_FreeSurface(word->s);
                word->s = nullptr;
            }
            if (word->t)
            {
                SDL_Rect r = {
                    placement->layout.x, placement->layout.y,
                    placement->layout.w, placement->layout.h
                };

                r.y -= tab->scrollY - 2 * BORDER_HEIGHT;

                if (r.x + r.w < 0 || r.x > WINDOW_W || r.y > WINDOW_H || r.y + r.h < 0)
                {
                    placement = placement->next;
                    continue;
                }

                SDL_RenderCopy(renderer, word->t, nullptr, &r);
            }

            placement = placement->next;
        }

        line = line->next;
    }
}

#define SCROLLBAR_WIDTH 8
#define SCROLLBAR_MIN_THUMB 30

int verticalScrollbarRect(const Tab *tab, SDL_Rect *thumbOut)
{
    if (!tab)
        return 0;

    int viewTop = 2 * BORDER_HEIGHT;
    int viewHeight = WINDOW_H - viewTop;
    if (viewHeight <= 0 || tab->MAXHEIGHT <= viewHeight)
        return 0;

    int thumbHeight = (int)((double)viewHeight * viewHeight / tab->MAXHEIGHT);
    if (thumbHeight < SCROLLBAR_MIN_THUMB)
        thumbHeight = SCROLLBAR_MIN_THUMB;
    if (thumbHeight > viewHeight)
        thumbHeight = viewHeight;

    int scrollRange = tab->MAXHEIGHT - viewHeight;
    int trackRange = viewHeight - thumbHeight;
    int thumbY = viewTop + (scrollRange > 0 && trackRange > 0 ? (int)((double)tab->scrollY / scrollRange * trackRange) : 0);

    if (thumbOut)
        *thumbOut = (SDL_Rect){WINDOW_W - SCROLLBAR_WIDTH, thumbY, SCROLLBAR_WIDTH, thumbHeight};
    return 1;
}

void drawVerticalScrollbar(const Tab *tab)
{
    SDL_Rect thumb;
    if (!verticalScrollbarRect(tab, &thumb))
        return;

    int viewTop = 2 * BORDER_HEIGHT;
    SDL_Rect track = {WINDOW_W - SCROLLBAR_WIDTH, viewTop, SCROLLBAR_WIDTH, WINDOW_H - viewTop};

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 60);
    SDL_RenderFillRect(renderer, &track);

    SDL_SetRenderDrawColor(renderer, 150, 150, 150, 180);
    SDL_RenderFillRect(renderer, &thumb);
}

void renderLayout(LayoutNode *root, Tab *tab)
{
    if (!root)
        return;

    if ((*tab).MAXHEIGHT > WINDOW_H)
    {
        if (tab->scrollY + WINDOW_H - 2 * BORDER_HEIGHT > (*tab).MAXHEIGHT)
            tab->scrollY = (*tab).MAXHEIGHT - WINDOW_H + 2 * BORDER_HEIGHT;
    }
    else
    {
        tab->scrollY = 0;
    }

    LayoutNode *ptr = root;

    while (ptr)
    {

        if (ptr->type == 2)
        {
            renderInlineLines(ptr, tab);
        }
        else
        {
            SDL_Rect r = ptr->layout.r;

            r.y -= tab->scrollY - 2 * BORDER_HEIGHT;

            if (r.x + r.w < 0 || r.x > WINDOW_W || r.y > WINDOW_H || r.y + r.h < 0)
            {
                ptr = ptr->next;
                continue;
            }

            if (MouseInitialized && MouseX > r.x && MouseX < r.x + r.w && MouseY > r.y && MouseY < r.y + r.h)
            {
                tab->hoveredElement = ptr;
            }

            SDL_SetRenderDrawColor(renderer, ptr->tag->style.background.r, ptr->tag->style.background.g, ptr->tag->style.background.b, ptr->tag->style.background.a);

            SDL_RenderFillRect(renderer, &r);

            // speculator.ini's render_images (collectImageSize/collectInlineSvgContent,
            // src/HTML/parser.c): an <img>'s fetched "src" or an inline <svg>'s own
            // markup, already decoded into img/svg's own surface. Lazily turned into
            // a texture here, on first paint, the same way src/HTML/inline_layout.c
            // already turns each word's text surface into a texture on first paint --
            // texture creation needs the renderer, which only this, the main thread,
            // owns. img and svg are separate union arms (each tag is only ever one
            // kind), so which pair of fields to use is picked once, here.
            SDL_Surface **surface = nullptr;
            SDL_Texture **texture = nullptr;
            if (ptr->tag->element.html.enum_ == HTML_ELEMENT_IMG)
            {
                surface = &ptr->tag->element.html.img.surface;
                texture = &ptr->tag->element.html.img.texture;
            }
            else if (ptr->tag->element.html.enum_ == HTML_ELEMENT_SVG)
            {
                surface = &ptr->tag->element.html.svg.surface;
                texture = &ptr->tag->element.html.svg.texture;
            }

            if (surface && *surface)
            {
                *texture = SDL_CreateTextureFromSurface(renderer, *surface);
                SDL_FreeSurface(*surface);
                *surface = nullptr;
            }
            if (texture && *texture)
            {
                SDL_RenderCopy(renderer, *texture, nullptr, &r);
            }

            SDL_SetRenderDrawColor(renderer, 100, 100, 100, 100);

            if (CSSPX(ptr->tag, border))
            {
                SDL_RenderDrawRect(renderer, &r);
            }
            if (CSSPX(ptr->tag, bordertop))
            {
                SDL_RenderDrawLine(renderer, r.x, r.y, r.x + r.w, r.y);
            }
            if (CSSPX(ptr->tag, borderright))
            {
                SDL_RenderDrawLine(renderer, r.x + r.w - 1, r.y, r.x + r.w - 1, r.y + r.h);
            }
            if (CSSPX(ptr->tag, borderbottom))
            {
                SDL_RenderDrawLine(renderer, r.x, r.y + r.h - 1, r.x + r.w, r.y + r.h - 1);
            }
            if (CSSPX(ptr->tag, borderleft))
            {
                SDL_RenderDrawLine(renderer, r.x, r.y, r.x, r.y + r.h);
            }
        }

        if (ptr->child)
        {
            renderLayout(ptr->child, tab);
        }

        ptr = ptr->next;
    }
}
