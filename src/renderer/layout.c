#include "HTML/formatting.h"
#include "HTML/dom_node.h"
#include "HTML/parser.h"
#include "browser/tabs.h"
#include "renderer/renderer.h"
#include "utils/dbj_config.h"
#include "utils/mouse.h"

#include <dbj_alloc.h>
#include <dbj_defer.h>

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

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

/* The triangle of a summary: pointing right, or down once its details is open. Every pixel
   is as solid as the part of it that is covered, which keeps the slanted sides smooth. */
static void renderMarker(const PositionedWord *item, const Tab *tab)
{
    constexpr int steps = 4; /* each pixel is looked at in 4 x 4 places */
    bool open = isOpen(item->node->tag->parent);
    SDL_Color color = item->node->tag->style.color;
    double size = item->layout.h, left = item->layout.x;
    double top = item->layout.y - tab->scrollY + 2 * BORDER_HEIGHT;

    for (int y = (int)floor(top); y < top + size; y++)
        for (int x = (int)floor(left); x < left + size; x++)
        {
            int covered = 0;
            for (int i = 0; i < steps * steps; i++)
            {
                double across = (x + (i % steps + 0.5) / steps - left) / size;
                double down = (y + (i / steps + 0.5) / steps - top) / size;
                double along = open ? down : across, side = open ? across : down;
                covered += along >= 0 && along <= 1 - fabs(2 * side - 1);
            }
            SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b,
                                   (Uint8)(color.a * covered / (steps * steps)));
            SDL_RenderDrawPoint(renderer, x, y);
        }
}

static void renderInlineLines(const LayoutNode *node, Tab *tab)
{
    for (const LineNode *line = node->lines; line; line = line->next)
    {
        hoverLinks(line, tab);
        for (const PositionedWord *item = line->text; item; item = item->next)
        {
            if (item->node->type == LAYOUT_MARKER)
                renderMarker(item, tab);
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

/* Draws the svg element tag at this size. Its markup is still in the page source, but two
   things in it are not for the svg decoder: currentColor becomes the text colour of tag, and
   attributes without quotes, which HTML allows, get them. nullptr when it cannot be drawn. */
static SDL_Texture *drawSvg(const dom_node *tag, int width, int height)
{
    static const char word[] = "currentColor";
    constexpr size_t wordLength = sizeof(word) - 1;

    const char *from = slice_ptr(tag->element.outer), *end = from + slice_len(tag->element.outer);
    /* The colour is shorter than the word, and a=b is the shortest that gets two quotes. */
    char *markup = DBJ_MALLOC((size_t)(end - from) * 2 + 1);
    if (!markup)
        return nullptr;
    defer { DBJ_FREE(markup); }

    size_t len = 0;
    bool inTag = false, quoteAdded = false;
    char quote = '\0';
    while (from < end)
    {
        if (quoteAdded && (*from == '>' || isspace((unsigned char)*from)))
        {
            markup[len++] = '"';
            quoteAdded = false;
        }
        if ((size_t)(end - from) >= wordLength && !strncasecmp(from, word, wordLength))
        {
            SDL_Color color = tag->style.color;
            len += (size_t)snprintf(markup + len, wordLength, "#%02x%02x%02x", color.r, color.g, color.b);
            from += wordLength;
            continue;
        }

        char now = *from++;
        markup[len++] = now;
        if (quote)
            quote = now == quote ? '\0' : quote;
        else if (inTag && !quoteAdded && (now == '"' || now == '\''))
            quote = now;
        else if (now == '<' || now == '>')
            inTag = now == '<';
        else if (inTag && !quoteAdded && now == '=' && from < end && !strchr(" \t\r\n\"'>", *from))
        {
            markup[len++] = '"';
            quoteAdded = true;
        }
    }

    SDL_RWops *stream = SDL_RWFromConstMem(markup, (int)len);
    if (!stream)
        return nullptr;
    SDL_Surface *drawn = IMG_LoadSizedSVG_RW(stream, width, height);
    SDL_RWclose(stream);
    if (!drawn)
        return nullptr;
    defer { SDL_FreeSurface(drawn); }
    return SDL_CreateTextureFromSurface(renderer, drawn);
}

/* The picture of an img or svg, in its box r on the screen. Textures are made here, when
   something is first painted: they need the renderer, which only the main thread uses. */
static void renderPicture(const LayoutNode *node, SDL_Rect r)
{
    HtmlElement *html = &node->tag->element.html;
    bool isSvg = html->enum_ == HTML_ELEMENT_SVG;
    if (!dbj_config.render_images || (!isSvg && html->enum_ != HTML_ELEMENT_IMG))
        return;

    int right = (int)lround(BOXPX(node, paddingright)), bottom = (int)lround(BOXPX(node, paddingbottom));
    int left = (int)lround(BOXPX(node, paddingleft)), top = (int)lround(BOXPX(node, paddingtop));
    r = (SDL_Rect){r.x + left, r.y + top, r.w - left - right, r.h - top - bottom};
    if (r.w <= 0 || r.h <= 0)
        return;

    if (isSvg && (html->svg.drawnWidth != r.w || html->svg.drawnHeight != r.h))
    {
        SDL_DestroyTexture(html->svg.texture);
        html->svg.texture = drawSvg(node->tag, r.w, r.h);
        html->svg.drawnWidth = r.w;
        html->svg.drawnHeight = r.h;
    }
    if (!isSvg && html->img.surface)
    {
        html->img.texture = SDL_CreateTextureFromSurface(renderer, html->img.surface);
        SDL_FreeSurface(html->img.surface);
        html->img.surface = nullptr;
    }

    SDL_Texture *texture = isSvg ? html->svg.texture : html->img.texture;
    if (texture)
        SDL_RenderCopy(renderer, texture, nullptr, &r);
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

        if (ptr->type == LAYOUT_TEXT || ptr->type == LAYOUT_BREAK || ptr->type == LAYOUT_MARKER)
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

            renderPicture(ptr, r);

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
