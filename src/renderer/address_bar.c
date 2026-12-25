#include "renderer/renderer.h"
#include "renderer/chrome.h"
#include "renderer/suggestions.h"
#include "browser/tabs.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <stdlib.h>

ImageElms searchIcons = {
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
    .r1 = 0,
    .r2 = 0,
    .r3 = 0,
    .r4 = 0,
    .r5 = 0,
    .r6 = 0};

SearchBar searchBar = {
    .defaultText = "Search the web",
    .r1 = 0,
    .t2 = nullptr};

int SHOW_SEARCH_SUGGESTION = 0;
int selectedSuggestion = -1;

constexpr size_t maxSuggestions = 6;

static void renderSearchSuggestion(void);

static size_t visibleSuggestions(const char **filtered, size_t capacity, SDL_Rect *rectOut, int *heightOut)
{
    if (!SHOW_SEARCH_SUGGESTION || !searchBar.r1 || !searchBar.text || !searchBar.text[0])
        return 0;

    size_t count = findSuggestions(searchBar.text, filtered, capacity);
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

char *suggestionAt(int x, int y)
{
    const char *filtered[maxSuggestions];
    SDL_Rect rect;
    int height;
    size_t count = visibleSuggestions(filtered, maxSuggestions, &rect, &height);
    if (!count)
        return nullptr;

    if (x < rect.x || x >= rect.x + rect.w || y < rect.y || y >= rect.y + rect.h)
        return nullptr;

    int row = height ? (y - rect.y) / height : -1;
    if (row < 0 || (size_t)row >= count)
        return nullptr;

    return DBJ_STRDUP(filtered[row]);
}

size_t suggestionCount(void)
{
    const char *filtered[maxSuggestions];
    SDL_Rect rect;
    int height;
    return visibleSuggestions(filtered, maxSuggestions, &rect, &height);
}

char *suggestionTextAt(int index)
{
    const char *filtered[maxSuggestions];
    SDL_Rect rect;
    int height;
    size_t count = visibleSuggestions(filtered, maxSuggestions, &rect, &height);
    if (index < 0 || (size_t)index >= count)
        return nullptr;

    return DBJ_STRDUP(filtered[index]);
}

SDL_Rect addressBarRect(void)
{
    int x1 = 14 * BORDER_PADDING + 4 * BORDER_ICON_H;
    int y1 = 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H - 1;
    int x2 = WINDOW_W - (4 * BORDER_PADDING + BORDER_ICON_H);
    int y2 = 3 * BORDER_HEIGHT / 2 + BORDER_ICON_H + 1;
    return (SDL_Rect){x1, y1, x2 - x1, y2 - y1};
}

/* Pixel x where searchBar.text itself starts drawing -- shared by the
   text/cursor rendering below and by mouseDown's click-to-cursor hit
   test (browser/events.c), so the two never drift apart. */
int addressTextStartX(void)
{
    return 20 * BORDER_PADDING + 5 * BORDER_ICON_H;
}

/* Pixel width of searchBar.text[0..cursor), measuring in place (text
   is searchBar's own buffer, not a literal) by poking a temporary
   nul at the boundary and restoring it right after. Single-threaded,
   synchronous: safe the same way addressCursorFromX is. */
static int addressTextWidthTo(char *text, size_t cursor)
{
    char saved = text[cursor];
    text[cursor] = '\0';
    int width = 0;
    dbj_ttf_lock();
    TTF_SizeUTF8(poppins_regular, text, &width, nullptr);
    dbj_ttf_unlock();
    text[cursor] = saved;
    return width;
}

/* Byte offset into text (searchBar's own buffer, not a literal, so
   this may poke/restore a temporary nul the same way addressTextWidthTo
   does) whose glyph boundary is closest to clickX -- the inverse of
   measuring a prefix's width. 0 for an empty bar or a click at/before
   the text start, matching "click an empty address bar shows the
   cursor at the beginning". */
int addressCursorFromX(char *text, int clickX)
{
    int textStart = addressTextStartX();
    size_t len = strlen(text);
    if (len == 0 || clickX <= textStart)
        return 0;

    int fullWidth = addressTextWidthTo(text, len);
    if (clickX >= textStart + fullWidth)
        return (int)len;

    size_t pos = 0;
    int prevWidth = 0;
    while (pos < len)
    {
        size_t next = pos + 1;
        while (next < len && (text[next] & 0xC0) == 0x80)
            next++;

        int width = addressTextWidthTo(text, next);
        if (clickX < textStart + (prevWidth + width) / 2)
            return (int)pos;

        prevWidth = width;
        pos = next;
    }
    return (int)len;
}

void drawSearchBar()
{

    if (!searchIcons.t1)
        initImageElms(&searchIcons);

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
    if (searchIcons.r1)
        filledCircleRGBA(renderer, r1.x + BORDER_ICON_H / 2, 3 * BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, searchIcons.t1, nullptr, &r1);

    SDL_Rect r2 = {
        5 * BORDER_PADDING + BORDER_ICON_H,
        3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (searchIcons.r2)
        filledCircleRGBA(renderer, r2.x + BORDER_ICON_H / 2, 3 * BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, searchIcons.t2, nullptr, &r2);

    SDL_Rect r3 = {
        8 * BORDER_PADDING + 2 * BORDER_ICON_H,
        3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (searchIcons.r3)
        filledCircleRGBA(renderer, r3.x + BORDER_ICON_H / 2, 3 * BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, searchIcons.t4, nullptr, &r3);

    SDL_Rect homeIconRect = {
        11 * BORDER_PADDING + 3 * BORDER_ICON_H,
        3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (searchIcons.r9)
        filledCircleRGBA(renderer, homeIconRect.x + BORDER_ICON_H / 2, 3 * BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, searchIcons.t9, nullptr, &homeIconRect);

    SDL_Rect addressRect = addressBarRect();
    roundedBoxRGBA(renderer, addressRect.x, addressRect.y, addressRect.x + addressRect.w, addressRect.y + addressRect.h, BORDER_ICON_H/2, MAIN_COLOR.r, MAIN_COLOR.g, MAIN_COLOR.b, MAIN_COLOR.a);

    SDL_Rect r4 = {
        17 * BORDER_PADDING + 4 * BORDER_ICON_H,
        3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};

    SDL_RenderCopy(renderer, borderIcons.t1, nullptr, &r4);

    if (strcmp(searchBar.text, "") == 0)
    {
        SDL_Rect textR = {
            addressTextStartX(),
            3 * BORDER_HEIGHT / 2 - searchBar.dth / 2,
            searchBar.dtw,
            searchBar.dth};
        SDL_RenderCopy(renderer, searchBar.t1, nullptr, &textR);
    }
    else
    {
        SDL_Rect textR = {
            addressTextStartX(),
            3 * BORDER_HEIGHT / 2 - searchBar.th / 2,
            searchBar.tw,
            searchBar.th};

        if (searchBar.r1 && searchBar.selected)
        {
            SDL_SetRenderDrawColor(renderer, 60, 110, 220, 160);
            SDL_RenderFillRect(renderer, &textR);
        }

        SDL_RenderCopy(renderer, searchBar.t2, nullptr, &textR);
    }

    if (searchBar.r1 && !searchBar.selected && (SDL_GetTicks() / 500) % 2 == 0)
    {
        size_t textLen = strlen(searchBar.text);
        size_t cursor = (size_t)searchBar.cursor;
        if (cursor > textLen)
            cursor = textLen;
        int cursorOffset = cursor == textLen ? searchBar.tw : addressTextWidthTo(searchBar.text, cursor);

        SDL_Rect r = {
            addressTextStartX() + cursorOffset + 1,
            3 * BORDER_HEIGHT / 2 - searchBar.th / 2,
            1,
            searchBar.th};
        SDL_SetRenderDrawColor(renderer, 250, 250, 250, 255);
        SDL_RenderFillRect(renderer, &r);
    }

    SDL_Rect r5 = {
        WINDOW_W - (7 * BORDER_PADDING + 2 * BORDER_ICON_H),
        3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (searchIcons.r4)
        filledCircleRGBA(renderer, r5.x + BORDER_ICON_H / 2, 3 * BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, currentTab && currentTab->bookmarked ? searchIcons.t8 : searchIcons.t5, nullptr, &r5);

    if (SHOW_SEARCH_SUGGESTION && searchBar.r1 && searchBar.text[0])
    {
        renderSearchSuggestion();
    }
}

static void renderSearchSuggestion(void)
{
    const char *filtered[maxSuggestions];
    SDL_Rect suggestionRect;
    int suggestionHeight;
    size_t count = visibleSuggestions(filtered, maxSuggestions, &suggestionRect, &suggestionHeight);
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
            SDL_Surface *surface = TTF_RenderUTF8_Blended(poppins_regular, filtered[i], tab_fg);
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

        if ((int)i == selectedSuggestion)
        {
            SDL_SetRenderDrawColor(renderer, 71, 71, 71, 255);
            SDL_Rect rowRect = {suggestionRect.x + 2, suggestionRect.y + (int)i * suggestionHeight, suggestionRect.w - 4, suggestionHeight};
            SDL_RenderFillRect(renderer, &rowRect);
        }

        SDL_RenderCopy(renderer, searchIcons.t7, nullptr, &icon_r);
        SDL_RenderCopy(renderer, textures[i], nullptr, &r);
    }
}
