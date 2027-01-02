#include "html/formatting.h"
#include "html/dom_node.h"
#include "html/parser.h"
#include "browser/tabs.h"
#include "browser/page.h"
#include "renderer/renderer.h"
#include "renderer/page_view_tool.h"
#include "utils/mouse.h"

#include <dbj_alloc.h>
#include <dbj_defer.h>

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

[[nodiscard]] static const dom_node *link_around(const dom_node *tag)
{
    for (; tag; tag = tag->parent)
        if (tag->kind == DOM_ELEMENT && tag->element.html.enum_ == HTML_ELEMENT_A &&
            dom_attr_find(tag->element.attrs, "href"))
            return tag;
    return nullptr;
}

/* How much of tag shows: its opacity, and that of everything around it. */
[[nodiscard]] static double opacity_of(const dom_node *tag)
{
    double opacity = 1;
    for (; tag; tag = tag->parent)
        opacity *= tag->style.opacity;
    return opacity;
}

static void set_color(SDL_Color color, double opacity)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, (Uint8)lround(color.a * opacity));
}

[[nodiscard]] static bool is_mouse_in(SDL_Rect r)
{
    return mouse_initialized && mouse_x > r.x && mouse_x < r.x + r.w && mouse_y > r.y && mouse_y < r.y + r.h;
}

/* A link can be several words, on several lines; the part of it on this line is one area,
   spaces included. */
static void hover_links(const text_line_node *line, page_t *page)
{
    for (const positioned_word *item = line->text, *next; item; item = next)
    {
        const dom_node *link = item->node->topology.tag->style.hidden ? nullptr : link_around(item->node->topology.tag);
        double left = item->layout.x, right = left + item->layout.w;
        double top = item->layout.y, bottom = top + item->layout.h;
        for (next = item->next; next && link && link_around(next->node->topology.tag) == link; next = next->next)
        {
            right = next->layout.x + next->layout.w;
            top = SDL_min(top, next->layout.y);
            bottom = SDL_max(bottom, next->layout.y + next->layout.h);
        }
        SDL_Rect area = {(int)left, (int)top - page->scrollY + 2 * BORDER_HEIGHT,
                         (int)(right - left), (int)(bottom - top)};
        if (link && is_mouse_in(area))
        {
            page->hoveredLink = link;
            page->hoveredRect = area;
        }
    }
}

/* The triangle of a summary: pointing right, or down once its details is open. Every pixel
   is as solid as the part of it that is covered, which keeps the slanted sides smooth. */
static void render_marker(const positioned_word *item, const page_t *page)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;
    constexpr int steps = 4; /* each pixel is looked at in 4 x 4 places */
    bool open = is_open(item->node->topology.tag->parent);
    SDL_Color color = item->node->topology.tag->style.color;
    double opacity = opacity_of(item->node->topology.tag);
    double size = item->layout.h, left = item->layout.x;
    double top = item->layout.y - page->scrollY + 2 * BORDER_HEIGHT;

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
            set_color(color, opacity * covered / (steps * steps));
            SDL_RenderDrawPoint(renderer, x, y);
        }
}

/* The element whose underline runs below node: not only the one directly around it. An
   inline box, such as a button, keeps out the underlines around it. */
[[nodiscard]] static const dom_node *underline_around(const layout_node *node)
{
    if (node->topology.type != LAYOUT_TEXT || node->topology.tag->style.hidden)
        return nullptr;
    for (const dom_node *tag = node->topology.tag->parent; tag; tag = tag->parent)
    {
        if (tag->style.underline)
            return tag;
        if (tag->style.displayOuter == DISPLAY_OUTER_INLINE && tag->style.displayInner != DISPLAY_INNER_FLOW)
            return nullptr;
    }
    return nullptr;
}

/* One stroke below all the words of the same element, and below the spaces between them. */
static void render_underlines(const text_line_node *line, const page_t *page)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;

    /* From the font files, as parts of the font size. FONT_DEFAULT, FONT_SYSTEM and
       FONT_FACE borrow Noto Sans' own numbers as a placeholder, same reasoning as
       text_extent() in html/inline_layout.c. */
    static const struct { double offset, thickness; } metrics[] = {
        [FONT_DEFAULT] = {0.075, 0.05},
        [FONT_SYSTEM] = {0.075, 0.05},
        [FONT_FACE] = {0.075, 0.05}};

    for (const positioned_word *item = line->text, *next; item; item = next)
    {
        const dom_node *tag = underline_around(item->node);
        double right = item->layout.x + item->layout.w;
        for (next = item->next; next && tag && underline_around(next->node) == tag; next = next->next)
            right = next->layout.x + next->layout.w;
        if (!tag)
            continue;

        css_font_family_tag family = tag->style.fontFamily.tag;
        double size = CSSPX(tag, fontsize);
        double offset = CSS_NUMERIC(tag, underlineOffset) ? CSSPX(tag, underlineOffset)
                                                          : floor(metrics[family].offset * size);
        int left = (int)lround(item->layout.x);
        SDL_Rect stroke = {left,
                           (int)round(line->baseline) + (int)lround(offset) - page->scrollY + 2 * BORDER_HEIGHT,
                           (int)lround(right) - left,
                           SDL_max(1, (int)(metrics[family].thickness * size))};
        set_color(tag->style.color, opacity_of(tag));
        SDL_RenderFillRect(renderer, &stroke);
    }
}

static void render_inline_lines(const layout_node *node, page_t *page)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;
    double paintScale = page_view_tool_instance()->scale;

    for (const text_line_node *line = node->geometry.textLines; line; line = line->next)
    {
        hover_links(line, page);
        render_underlines(line, page);
        for (const positioned_word *item = line->text; item; item = item->next)
        {
            if (item->node->topology.tag->style.hidden)
                continue;
            if (item->node->topology.type == LAYOUT_MARKER)
                render_marker(item, page);
            text_word *word = item->word;
            if (!word || (!word->s && !word->t))
                continue;

            if (!word->t)
            {
                word->t = SDL_CreateTextureFromSurface(renderer, word->s);
                SDL_FreeSurface(word->s);
                word->s = nullptr;
            }

            SDL_Rect r = {(int)lround(item->layout.x), (int)round(line->baseline) - word->ascent - page->scrollY + 2 * BORDER_HEIGHT,
                          word->width, word->height};
            if (word->t && r.x + r.w >= 0 && r.x <= WINDOW_W / paintScale && r.y <= WINDOW_H / paintScale && r.y + r.h >= 0)
            {
                SDL_SetTextureAlphaMod(word->t, (Uint8)lround(255 * opacity_of(item->node->topology.tag)));
                SDL_RenderCopy(renderer, word->t, nullptr, &r);
            }
        }
    }
}

#define SCROLLBAR_WIDTH 8
#define SCROLLBAR_MIN_THUMB 30

bool vertical_scrollbar_rect(const page_t *page, SDL_Rect *thumbOut)
{
    if (!page)
        return false;

    int viewTop = 2 * BORDER_HEIGHT;
    int viewHeight = WINDOW_H - viewTop;
    if (viewHeight <= 0 || page->MAXHEIGHT <= viewHeight)
        return false;

    int thumbHeight = (int)((double)viewHeight * viewHeight / page->MAXHEIGHT);
    if (thumbHeight < SCROLLBAR_MIN_THUMB)
        thumbHeight = SCROLLBAR_MIN_THUMB;
    if (thumbHeight > viewHeight)
        thumbHeight = viewHeight;

    int scrollRange = page->MAXHEIGHT - viewHeight;
    int trackRange = viewHeight - thumbHeight;
    int thumbY = viewTop + (scrollRange > 0 && trackRange > 0 ? (int)((double)page->scrollY / scrollRange * trackRange) : 0);

    if (thumbOut)
        *thumbOut = (SDL_Rect){WINDOW_W - SCROLLBAR_WIDTH, thumbY, SCROLLBAR_WIDTH, thumbHeight};
    return true;
}

void draw_vertical_scrollbar(const page_t *page)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;

    SDL_Rect thumb;
    if (!page->scrollbar_rect(page, &thumb))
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
[[nodiscard]] static SDL_Texture *draw_svg(const dom_node *tag, int width, int height)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;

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
static void render_picture(const layout_node *node, SDL_Rect r)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;

    html_element *html = &node->topology.tag->element.html;
    bool isSvg = html->enum_ == HTML_ELEMENT_SVG;
    if (!isSvg && html->enum_ != HTML_ELEMENT_IMG)
        return;

    int right = (int)lround(box_inset(node, SIDE_RIGHT)), bottom = (int)lround(box_inset(node, SIDE_BOTTOM));
    int left = (int)lround(box_inset(node, SIDE_LEFT)), top = (int)lround(box_inset(node, SIDE_TOP));
    r = (SDL_Rect){r.x + left, r.y + top, r.w - left - right, r.h - top - bottom};
    if (r.w <= 0 || r.h <= 0)
        return;

    if (isSvg && (html->svg.drawnWidth != r.w || html->svg.drawnHeight != r.h))
    {
        SDL_DestroyTexture(html->svg.texture);
        html->svg.texture = draw_svg(node->topology.tag, r.w, r.h);
        html->svg.drawnWidth = r.w;
        html->svg.drawnHeight = r.h;
    }
    if (!isSvg && html->img.surface)
    {
        html->img.texture = SDL_CreateTextureFromSurface(renderer, html->img.surface);
        SDL_SetTextureScaleMode(html->img.texture, SDL_ScaleModeLinear);
        SDL_FreeSurface(html->img.surface);
        html->img.surface = nullptr;
    }

    SDL_Texture *texture = isSvg ? html->svg.texture : html->img.texture;
    if (texture)
    {
        SDL_SetTextureAlphaMod(texture, (Uint8)lround(255 * opacity_of(node->topology.tag)));
        SDL_RenderCopy(renderer, texture, nullptr, &r);
    }
}

/* All four sides are drawn solid. They do not overlap, since a colour may be see-through. */
static void render_borders(const dom_node *tag, SDL_Rect r, double opacity)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;

    int top = (int)border_px(tag, SIDE_TOP), bottom = (int)border_px(tag, SIDE_BOTTOM);
    int left = (int)border_px(tag, SIDE_LEFT), right = (int)border_px(tag, SIDE_RIGHT);
    const SDL_Rect sides[boxSides] = {
        [SIDE_TOP] = {r.x, r.y, r.w, top},
        [SIDE_RIGHT] = {r.x + r.w - right, r.y + top, right, r.h - top - bottom},
        [SIDE_BOTTOM] = {r.x, r.y + r.h - bottom, r.w, bottom},
        [SIDE_LEFT] = {r.x, r.y + top, left, r.h - top - bottom}};

    for (int side = 0; side < boxSides; side++)
    {
        const css_border *border = &tag->style.border[side];
        if (sides[side].w <= 0 || sides[side].h <= 0)
            continue;
        set_color(border->colored ? border->color : tag->style.color, opacity);
        SDL_RenderFillRect(renderer, &sides[side]);
    }
}

static void render_box(const layout_node *node, SDL_Rect r)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;
    double opacity = opacity_of(node->topology.tag);

    set_color(node->topology.tag->style.background, opacity);
    SDL_RenderFillRect(renderer, &r);
    render_picture(node, r);
    render_borders(node->topology.tag, r, opacity);
    if (node->topology.tag->style.framed)
    {
        set_color((SDL_Color){100, 100, 100, 100}, opacity);
        SDL_RenderDrawRect(renderer, &r);
    }
}

[[nodiscard]] static const dom_node *child_of_kind(const dom_node *parent, html_element_enum kind)
{
    for (const dom_node *tag = parent ? parent->first : nullptr; tag; tag = tag->next)
        if (tag->kind == DOM_ELEMENT && tag->element.html.enum_ == kind)
            return tag;
    return nullptr;
}

void render_page_background(const page_t *page)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;

    const dom_node *html = page->DOM;
    if (html && html->element.html.enum_ != HTML_ELEMENT_HTML)
        html = child_of_kind(html, HTML_ELEMENT_HTML);
    const dom_node *body = child_of_kind(html, HTML_ELEMENT_BODY);
    const dom_node *from = html && !html->style.background.a && body ? body : html;
    if (!from)
        return;

    /* WINDOW_W/WINDOW_H are device pixels; under Page View's per-column scale (paintScale < 1,
       SDL_RenderSetScale already in effect when this runs per column) a rect sized in those
       raw numbers would be shrunk again on top of that scale, covering only the column's
       top-left corner instead of the whole column -- divide by paintScale, same as
       render_layout()/render_inline_lines() already do for their own cull checks, so this
       still fills the whole column once SDL's own scaling is applied. */
    double paintScale = page_view_tool_instance()->scale;
    SDL_Rect viewport = {0, 2 * BORDER_HEIGHT, (int)lround(WINDOW_W / paintScale),
                         (int)lround((WINDOW_H - 2 * BORDER_HEIGHT) / paintScale)};
    set_color(from->style.background, 1);
    SDL_RenderFillRect(renderer, &viewport);
}

void render_layout(layout_node *root, page_t *page)
{
    if (!root)
        return;

    /* Page View (src/renderer/page_view_tool.c) sets scrollY itself, once per column, to
       a page-height slice that this ordinary clamp -- written for one normal, unscaled
       screenful -- knows nothing about; skip it there and trust what it set. */
    if (!page_view_tool_instance()->active)
    {
        if ((*page).MAXHEIGHT > WINDOW_H)
        {
            if (page->scrollY + WINDOW_H - 2 * BORDER_HEIGHT > (*page).MAXHEIGHT)
                page->scrollY = (*page).MAXHEIGHT - WINDOW_H + 2 * BORDER_HEIGHT;
        }
        else
        {
            page->scrollY = 0;
        }
    }

    double paintScale = page_view_tool_instance()->scale;
    layout_node *ptr = root;

    while (ptr)
    {
        bool clips = false;
        SDL_Rect r = {0};
        SDL_Rect paddingBox = {0}; /* overflow clips here, inside the border -- never the border box itself */

        if (ptr->topology.type == LAYOUT_TEXT || ptr->topology.type == LAYOUT_BREAK || ptr->topology.type == LAYOUT_MARKER)
        {
            /* drawn by the run they are in */
        }
        else if (ptr->topology.type == LAYOUT_RUN)
        {
            render_inline_lines(ptr, page);
        }
        else
        {
            r = ptr->geometry.rect.r;

            r.y -= page->scrollY - 2 * BORDER_HEIGHT;

            if (r.x + r.w < 0 || r.x > WINDOW_W / paintScale || r.y > WINDOW_H / paintScale || r.y + r.h < 0)
            {
                ptr = ptr->topology.next;
                continue;
            }

            if (is_mouse_in(r) && !ptr->topology.tag->style.hidden)
            {
                page->hoveredLink = link_around(ptr->topology.tag);
                page->hoveredRect = r;
                if (details_of(ptr->topology.tag))
                    page->hoveredDetails = details_of(ptr->topology.tag);
            }

            if (!ptr->topology.tag->style.hidden)
                render_box(ptr, r);

            /* html and body belong to the window: the page already scrolls as a whole,
               so overflow set there must not clip it -- same rule a real browser applies,
               propagating it to the viewport instead of a box. */
            html_element_enum kind = ptr->topology.tag->element.html.enum_;
            clips = ptr->topology.tag->style.clipsOverflow && !ptr->topology.tag->style.hidden &&
                    kind != HTML_ELEMENT_HTML && kind != HTML_ELEMENT_BODY;
            if (clips)
            {
                int left = (int)lround(border_px(ptr->topology.tag, SIDE_LEFT));
                int right = (int)lround(border_px(ptr->topology.tag, SIDE_RIGHT));
                int top = (int)lround(border_px(ptr->topology.tag, SIDE_TOP));
                int bottom = (int)lround(border_px(ptr->topology.tag, SIDE_BOTTOM));
                paddingBox = (SDL_Rect){r.x + left, r.y + top, r.w - left - right, r.h - top - bottom};
            }
        }

        if (ptr->topology.child)
        {
            if (!clips)
            {
                page->render(ptr->topology.child, page);
            }
            else if (paddingBox.w <= 0 || paddingBox.h <= 0)
            {
                /* nothing of the children could ever show -- a closed menu with height 0,
                   say. Leave the clip untouched and paint nothing, rather than hand SDL a
                   degenerate rect. */
            }
            else
            {
                /* overflow: hidden/clip -- children paint no further out than the padding
                   box. Nests correctly under an ancestor that also clips, since the new
                   clip is intersected with whatever was already active, not just set to
                   paddingBox. */
                SDL_Renderer *renderer = renderer_instance()->renderer;
                bool hadClip = SDL_RenderIsClipEnabled(renderer);
                SDL_Rect previousClip, clipRect = paddingBox;
                SDL_RenderGetClipRect(renderer, &previousClip);
                /* SDL_IntersectRect() is false when the two rects do not overlap at all --
                   then there is nothing left to clip to, not an empty clipRect to hand SDL. */
                bool visible = !hadClip || SDL_IntersectRect(&previousClip, &paddingBox, &clipRect);

                if (visible)
                {
                    SDL_RenderSetClipRect(renderer, &clipRect);
                    page->render(ptr->topology.child, page);
                    SDL_RenderSetClipRect(renderer, hadClip ? &previousClip : nullptr);
                }
            }
        }

        ptr = ptr->topology.next;
    }
}
