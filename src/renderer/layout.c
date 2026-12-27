#include "HTML/formatting.h"
#include "HTML/dom_node.h"
#include "HTML/parser.h"
#include "browser/tabs.h"
#include "renderer/renderer.h"
#include "utils/mouse.h"

#include <math.h>

static const dom_node *linkAround(const dom_node *tag)
{
    for (; tag; tag = tag->parent)
        if (tag->kind == DOM_ELEMENT && tag->element.html.enum_ == HTML_ELEMENT_A &&
            dom_attr_find(tag->element.attrs, "href"))
            return tag;
    return nullptr;
}

static bool isMouseIn(SDL_Rect r)
{
    return MouseInitialized && MouseX > r.x && MouseX < r.x + r.w && MouseY > r.y && MouseY < r.y + r.h;
}

/* A link can be several words, on several lines; the part of it on this line is one area,
   spaces included. */
static void hoverLinks(const LineNode *line, Tab *tab)
{
    for (const PositionedWord *item = line->text, *next; item; item = next)
    {
        const dom_node *link = linkAround(item->node->tag);
        double left = item->layout.x, right = left, top = item->layout.y, bottom = top;
        for (next = item; next && linkAround(next->node->tag) == link; next = next->next)
        {
            right = next->layout.x + next->layout.w;
            top = SDL_min(top, next->layout.y);
            bottom = SDL_max(bottom, next->layout.y + next->layout.h);
        }
        SDL_Rect area = {(int)left, (int)top - tab->scrollY + 2 * BORDER_HEIGHT,
                         (int)(right - left), (int)(bottom - top)};
        if (link && isMouseIn(area))
        {
            tab->hoveredLink = link;
            tab->hoveredRect = area;
        }
    }
}

static void renderInlineLines(const LayoutNode *node, Tab *tab)
{
    for (const LineNode *line = node->lines; line; line = line->next)
    {
        hoverLinks(line, tab);
        for (const PositionedWord *item = line->text; item; item = item->next)
        {
            Text *word = item->word;
            if (!word || (!word->s && !word->t))
                continue;

            if (!word->t)
            {
                word->t = SDL_CreateTextureFromSurface(renderer, word->s);
                SDL_FreeSurface(word->s);
                word->s = nullptr;
            }

            SDL_Rect r = {(int)lround(item->layout.x), (int)item->layout.y - tab->scrollY + 2 * BORDER_HEIGHT,
                          word->width, word->height};
            if (word->t && r.x + r.w >= 0 && r.x <= WINDOW_W && r.y <= WINDOW_H && r.y + r.h >= 0)
                SDL_RenderCopy(renderer, word->t, nullptr, &r);
        }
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

        if (ptr->type == LAYOUT_TEXT || ptr->type == LAYOUT_BREAK)
        {
            /* drawn by the run they are in */
        }
        else if (ptr->type == LAYOUT_RUN)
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

            if (isMouseIn(r))
            {
                tab->hoveredLink = linkAround(ptr->tag);
                tab->hoveredRect = r;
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
