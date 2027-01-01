#include "renderer/renderer.h"
#include "renderer/chrome.h"
#include "renderer/suggestions.h"
#include "browser/tabs.h"
#include "browser/tabbar.h"
#include "browser/searchbar.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <stdlib.h>

image_elms search_icons = {
    .src1 = "assets/icons/back.png",
    .src2 = "assets/icons/forward.png",
    .src3 = "assets/icons/x.png",
    .src4 = "assets/icons/reload.png",
    .src5 = "assets/icons/star.png",
    .src6 = "assets/icons/settings.png",
    .src7 = "assets/icons/search.png",
    .src8 = "assets/icons/star_filled.png",
    .src9 = "assets/icons/home.png",
    .t1 = nullptr,
    .t2 = nullptr,
    .t3 = nullptr,
    .t4 = nullptr,
    .t5 = nullptr,
    .t6 = nullptr,
    .r1 = false,
    .r2 = false,
    .r3 = false,
    .r4 = false,
    .r5 = false,
    .r6 = false};

constexpr size_t maxSuggestions = 6;

static void render_search_suggestion(void);

[[nodiscard]] static size_t visible_suggestions(const char **filtered, size_t capacity, SDL_Rect *rectOut, int *heightOut)
{
    search_bar_t *search_bar = search_bar_instance();

    if (!search_bar->showSuggestions || !search_bar->r1 || !search_bar->text || !search_bar->text[0])
        return 0;

    size_t count = find_suggestions(search_bar->text, filtered, capacity);
    if (!count)
        return 0;

    int suggestionHeight = BORDER_HEIGHT - 4;
    SDL_Rect suggestionRect = {
        11 * BORDER_PADDING + 5 * BORDER_ICON_H,
        2 * BORDER_HEIGHT + 5,
        WINDOW_W - (4 * BORDER_PADDING + BORDER_ICON_H),
        suggestionHeight * (int)count};
    suggestionRect.w -= suggestionRect.x;

    *rectOut = suggestionRect;
    *heightOut = suggestionHeight;
    return count;
}

char *suggestion_at(int x, int y)
{
    const char *filtered[maxSuggestions];
    SDL_Rect rect;
    int height;
    size_t count = visible_suggestions(filtered, maxSuggestions, &rect, &height);
    if (!count)
        return nullptr;

    if (x < rect.x || x >= rect.x + rect.w || y < rect.y || y >= rect.y + rect.h)
        return nullptr;

    int row = height ? (y - rect.y) / height : -1;
    if (row < 0 || (size_t)row >= count)
        return nullptr;

    return DBJ_STRDUP(filtered[row]);
}

size_t suggestion_count(void)
{
    const char *filtered[maxSuggestions];
    SDL_Rect rect;
    int height;
    return visible_suggestions(filtered, maxSuggestions, &rect, &height);
}

char *suggestion_text_at(int index)
{
    const char *filtered[maxSuggestions];
    SDL_Rect rect;
    int height;
    size_t count = visible_suggestions(filtered, maxSuggestions, &rect, &height);
    if (index < 0 || (size_t)index >= count)
        return nullptr;

    return DBJ_STRDUP(filtered[index]);
}

SDL_Rect address_bar_rect(void)
{
    int x1 = 14 * BORDER_PADDING + 4 * BORDER_ICON_H;
    int y1 = 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H - 1;
    int x2 = WINDOW_W - (4 * BORDER_PADDING + BORDER_ICON_H);
    int y2 = 3 * BORDER_HEIGHT / 2 + BORDER_ICON_H + 1;
    return (SDL_Rect){x1, y1, x2 - x1, y2 - y1};
}

/* Pixel x where search_bar.text itself starts drawing -- shared by the
   text/cursor rendering below and by mouse_down's click-to-cursor hit
   test (browser/events.c), so the two never drift apart. */
int address_text_start_x(void)
{
    return 20 * BORDER_PADDING + 5 * BORDER_ICON_H;
}

/* Pixel width of search_bar.text[0..cursor), measuring in place (text
   is search_bar's own buffer, not a literal) by poking a temporary
   nul at the boundary and restoring it right after. Single-threaded,
   synchronous: safe the same way address_cursor_from_x is. */
[[nodiscard]] static int address_text_width_to(char *text, size_t cursor)
{
    char saved = text[cursor];
    text[cursor] = '\0';
    int width = 0;
    dbj_ttf_lock();
    TTF_SizeUTF8(chrome_font_regular, text, &width, nullptr);
    dbj_ttf_unlock();
    text[cursor] = saved;
    return width;
}

/* Byte offset into text (search_bar's own buffer, not a literal, so
   this may poke/restore a temporary nul the same way address_text_width_to
   does) whose glyph boundary is closest to clickX -- the inverse of
   measuring a prefix's width. 0 for an empty bar or a click at/before
   the text start, matching "click an empty address bar shows the
   cursor at the beginning". */
int address_cursor_from_x(char *text, int clickX)
{
    int textStart = address_text_start_x();
    size_t len = strlen(text);
    if (len == 0 || clickX <= textStart)
        return 0;

    int fullWidth = address_text_width_to(text, len);
    if (clickX >= textStart + fullWidth)
        return (int)len;

    size_t pos = 0;
    int prevWidth = 0;
    while (pos < len)
    {
        size_t next = pos + 1;
        while (next < len && (text[next] & 0xC0) == 0x80)
            next++;

        int width = address_text_width_to(text, next);
        if (clickX < textStart + (prevWidth + width) / 2)
            return (int)pos;

        prevWidth = width;
        pos = next;
    }
    return (int)len;
}

void draw_search_bar()
{
    SDL_Renderer *renderer = renderer_instance()->renderer;
    search_bar_t *search_bar = search_bar_instance();

    if (!search_icons.t1)
        init_image_elms(&search_icons);

    SDL_Rect search_rect = {
        0, BORDER_HEIGHT,
        WINDOW_W,
        BORDER_HEIGHT};

    SDL_SetRenderDrawColor(renderer, ACCENT_COLOR.r, ACCENT_COLOR.g, ACCENT_COLOR.b, ACCENT_COLOR.a);
    SDL_RenderFillRect(renderer, &search_rect);

    SDL_Rect r1 = {
        2 * BORDER_PADDING,
        3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (search_icons.r1)
        filledCircleRGBA(renderer, r1.x + BORDER_ICON_H / 2, 3 * BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, search_icons.t1, nullptr, &r1);

    SDL_Rect r2 = {
        5 * BORDER_PADDING + BORDER_ICON_H,
        3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (search_icons.r2)
        filledCircleRGBA(renderer, r2.x + BORDER_ICON_H / 2, 3 * BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, search_icons.t2, nullptr, &r2);

    SDL_Rect r3 = {
        8 * BORDER_PADDING + 2 * BORDER_ICON_H,
        3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (search_icons.r3)
        filledCircleRGBA(renderer, r3.x + BORDER_ICON_H / 2, 3 * BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, search_icons.t4, nullptr, &r3);

    SDL_Rect homeIconRect = {
        11 * BORDER_PADDING + 3 * BORDER_ICON_H,
        3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (search_icons.r9)
        filledCircleRGBA(renderer, homeIconRect.x + BORDER_ICON_H / 2, 3 * BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, search_icons.t9, nullptr, &homeIconRect);

    SDL_Rect addressRect = address_bar_rect();
    roundedBoxRGBA(renderer, addressRect.x, addressRect.y, addressRect.x + addressRect.w, addressRect.y + addressRect.h, BORDER_ICON_H/2, MAIN_COLOR.r, MAIN_COLOR.g, MAIN_COLOR.b, MAIN_COLOR.a);

    SDL_Rect r4 = {
        17 * BORDER_PADDING + 4 * BORDER_ICON_H,
        3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};

    SDL_RenderCopy(renderer, border_icons.t1, nullptr, &r4);

    if (strcmp(search_bar->text, "") == 0)
    {
        SDL_Rect textR = {
            address_text_start_x(),
            3 * BORDER_HEIGHT / 2 - search_bar->dth / 2,
            search_bar->dtw,
            search_bar->dth};
        SDL_RenderCopy(renderer, search_bar->t1, nullptr, &textR);
    }
    else
    {
        SDL_Rect textR = {
            address_text_start_x(),
            3 * BORDER_HEIGHT / 2 - search_bar->th / 2,
            search_bar->tw,
            search_bar->th};

        if (search_bar->r1 && search_bar->selected)
        {
            SDL_SetRenderDrawColor(renderer, 60, 110, 220, 160);
            SDL_RenderFillRect(renderer, &textR);
        }

        SDL_RenderCopy(renderer, search_bar->t2, nullptr, &textR);
    }

    if (search_bar->r1 && !search_bar->selected && (SDL_GetTicks() / 500) % 2 == 0)
    {
        size_t textLen = strlen(search_bar->text);
        size_t cursor = (size_t)search_bar->cursor;
        if (cursor > textLen)
            cursor = textLen;
        int cursorOffset = cursor == textLen ? search_bar->tw : address_text_width_to(search_bar->text, cursor);

        SDL_Rect r = {
            address_text_start_x() + cursorOffset + 1,
            3 * BORDER_HEIGHT / 2 - search_bar->th / 2,
            1,
            search_bar->th};
        SDL_SetRenderDrawColor(renderer, 250, 250, 250, 255);
        SDL_RenderFillRect(renderer, &r);
    }

    SDL_Rect r5 = {
        WINDOW_W - (7 * BORDER_PADDING + 2 * BORDER_ICON_H),
        3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (search_icons.r4)
        filledCircleRGBA(renderer, r5.x + BORDER_ICON_H / 2, 3 * BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    tab_t *bookmarkTab = tab_bar_current(tab_bar_instance());
    SDL_RenderCopy(renderer, bookmarkTab && bookmarkTab->bookmarked ? search_icons.t8 : search_icons.t5, nullptr, &r5);

    if (search_bar->showSuggestions && search_bar->r1 && search_bar->text[0])
    {
        render_search_suggestion();
    }
}

static void render_search_suggestion(void)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;
    search_bar_t *search_bar = search_bar_instance();

    const char *filtered[maxSuggestions];
    SDL_Rect suggestionRect;
    int suggestionHeight;
    size_t count = visible_suggestions(filtered, maxSuggestions, &suggestionRect, &suggestionHeight);
    if (!count)
        return;

    roundedBoxRGBA(renderer,
                   suggestionRect.x,
                   suggestionRect.y,
                   suggestionRect.x + suggestionRect.w,
                   suggestionRect.y + suggestionRect.h,
                   10,
                   MAIN_COLOR.r, MAIN_COLOR.g, MAIN_COLOR.b, MAIN_COLOR.a);

    roundedRectangleRGBA(renderer,
                         suggestionRect.x,
                         suggestionRect.y,
                         suggestionRect.x + suggestionRect.w,
                         suggestionRect.y + suggestionRect.h,
                         10,
                         ACCENT_COLOR.r, ACCENT_COLOR.g, ACCENT_COLOR.b, ACCENT_COLOR.a);

    SDL_Rect r = {
        suggestionRect.x + BORDER_ICON_H + BORDER_PADDING * 6,
        suggestionRect.y + suggestionHeight / 2,
        0,
        0};

    SDL_Rect icon_r = {
        suggestionRect.x + BORDER_PADDING * 3,
        suggestionRect.y + suggestionHeight / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};

    static const char *labels[maxSuggestions];
    static SDL_Texture *textures[maxSuggestions];
    static int widths[maxSuggestions], heights[maxSuggestions];
    for (size_t i = 0; i < count; i++)
    {
        if (labels[i] != filtered[i])
        {
            dbj_ttf_lock();
            SDL_Surface *surface = TTF_RenderUTF8_Blended(chrome_font_regular, filtered[i], tab_fg);
            dbj_ttf_unlock();
            if (!surface)
                continue;
            defer { SDL_FreeSurface(surface); }
            SDL_DestroyTexture(textures[i]);
            textures[i] = SDL_CreateTextureFromSurface(renderer, surface);
            widths[i] = surface->w;
            heights[i] = surface->h;
            labels[i] = textures[i] ? filtered[i] : nullptr;
        }
        r.w = widths[i];
        r.h = heights[0];
        r.y = suggestionRect.y + (int)i * suggestionHeight + suggestionHeight / 2 - r.h / 2;
        icon_r.y = suggestionRect.y + (int)i * suggestionHeight + suggestionHeight / 2 - BORDER_ICON_H / 2;

        if ((int)i == search_bar->selectedSuggestion)
        {
            SDL_SetRenderDrawColor(renderer, 71, 71, 71, 255);
            SDL_Rect rowRect = {suggestionRect.x + 2, suggestionRect.y + (int)i * suggestionHeight, suggestionRect.w - 4, suggestionHeight};
            SDL_RenderFillRect(renderer, &rowRect);
        }

        SDL_RenderCopy(renderer, search_icons.t7, nullptr, &icon_r);
        SDL_RenderCopy(renderer, textures[i], nullptr, &r);
    }
}
