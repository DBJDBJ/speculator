#include "browser/tabs.h"
#include "renderer/renderer.h"
#include "renderer/chrome.h"

#include <dbj_defer.h>

#include <math.h>

ImageElms borderIcons = {
    .src1 = "assets/icons/logo.png",
    .src2 = "assets/icons/left.png",
    .src3 = "assets/icons/minus-square.png",
    .src4 = "assets/icons/right.png",
    .src5 = "assets/icons/x.png",
    .src6 = "assets/icons/add.png",
    .src8 = "assets/icons/settings.png",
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

static void drawLoadingIndicator(SDL_Rect area)
{
    static SDL_Texture *glyph = nullptr;
    static int glyphW = 0, glyphH = 0;

    if (!glyph)
    {
        dbj_ttf_lock();
        SDL_Surface *surface = TTF_RenderUTF8_Blended(poppins_bold, "*", tab_fg);
        dbj_ttf_unlock();
        if (!surface)
            return;
        defer { SDL_FreeSurface(surface); }
        glyph = SDL_CreateTextureFromSurface(renderer, surface);
        glyphW = surface->w;
        glyphH = surface->h;
    }
    if (!glyph)
        return;

    const float periodMs = 900.0f;
    float phase = fmodf((float)SDL_GetTicks(), periodMs) / periodMs;
    float bounce = phase < 0.5f ? phase * 2.0f : 2.0f - phase * 2.0f;

    int travel = area.w - glyphW;
    if (travel < 0)
        travel = 0;

    SDL_Rect glyphRect = {
        area.x + (int)(bounce * travel),
        area.y + (area.h - glyphH) / 2,
        glyphW,
        glyphH};
    SDL_RenderCopy(renderer, glyph, nullptr, &glyphRect);
}

void drawBorder(Tab *tabHead, int tabOffset)
{

    if (borderIcons.t1 == 0)
    {
        initImageElms(&borderIcons);
    }

    SDL_Rect border_rect = {
        0, 0,
        WINDOW_W,
        BORDER_HEIGHT};

    SDL_SetRenderDrawColor(renderer, MAIN_COLOR.r, MAIN_COLOR.g, MAIN_COLOR.b, MAIN_COLOR.a);

    SDL_RenderFillRect(renderer, &border_rect);

    SDL_Rect menuRect = {
        (MENU_BUTTON_WIDTH - BORDER_ICON_H) / 2,
        BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (borderIcons.r8)
        filledCircleRGBA(renderer, menuRect.x + BORDER_ICON_H / 2, BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, borderIcons.t8, nullptr, &menuRect);

    Tab *temp = tabHead;
    int x = MENU_BUTTON_WIDTH + 2 * BORDER_PADDING - tabOffset;

    SDL_SetRenderDrawColor(renderer, 150, 8, 255, 255);
    while (temp != nullptr)
    {
        if (temp->state == TAB_READY && temp->titleSurface)
        {
            SDL_Texture *title = SDL_CreateTextureFromSurface(renderer, temp->titleSurface);
            if (title)
            {
                SDL_DestroyTexture(temp->titleTexture);
                temp->titleTexture = title;
            }
            SDL_FreeSurface(temp->titleSurface);
            temp->titleSurface = nullptr;
        }

        int tabW = tabWidth(temp);
        SDL_Rect r = {
            x,
            BORDER_PADDING * 1.3,
            tabW,
            BORDER_HEIGHT - 2.6 * BORDER_PADDING};

        if (temp == currentTab)
        {
            roundedBoxRGBA(renderer,
                           r.x,
                           r.y,
                           r.x + r.w,
                           r.y + r.h,
                           5,
                           ACCENT_COLOR.r, ACCENT_COLOR.g, ACCENT_COLOR.b, ACCENT_COLOR.a
                        );
        }
        else
        {

            SDL_SetRenderDrawColor(renderer, 101, 101, 101, 101);
            SDL_RenderDrawLine(renderer, r.x + r.w, r.y + 5, r.x + r.w, r.y + r.h - 5);
        }

        int w, h;
        SDL_QueryTexture(temp->titleTexture, nullptr, nullptr, &w, &h);

        SDL_Rect faviconRect = {
            r.x + BORDER_PADDING * 2,
            BORDER_HEIGHT / 2 - (FAVICON_WIDTH) / 2,
            FAVICON_WIDTH,
            FAVICON_WIDTH};

        if (temp->state == TAB_LOADING)
        {
            drawLoadingIndicator(faviconRect);
        }
        else
        {
            SDL_SetRenderDrawColor(renderer, temp->faviconColor.r, temp->faviconColor.g, temp->faviconColor.b, 255);
            SDL_RenderFillRect(renderer, &faviconRect);
        }

        int wdth = w > TAB_WIDTH - 40 - FAVICON_WIDTH ? TAB_WIDTH - 40 - FAVICON_WIDTH : w;
        SDL_Rect textRect = {
            r.x + BORDER_PADDING * 4 + FAVICON_WIDTH,
            BORDER_HEIGHT / 2 - (BORDER_ICON_H + 4.5) / 2,
            (wdth + 0.0) / h * (BORDER_ICON_H + 4.5),
            BORDER_ICON_H + 4.5};

        SDL_Rect textRectSrc = {
            0,
            0,
            wdth,
            h};

        SDL_RenderCopy(renderer, temp->titleTexture, &textRectSrc, &textRect);

        SDL_Rect buttonRect = {
            r.x + r.w - BORDER_PADDING * 2 - BORDER_ICON_H,
            BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
            BORDER_ICON_H,
            BORDER_ICON_H};
        if (temp == hoveredCloseTab)
            filledCircleRGBA(renderer, buttonRect.x + BORDER_ICON_H / 2, BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
        SDL_RenderCopy(renderer, borderIcons.t5, nullptr, &buttonRect);

        x += tabW + 2 * BORDER_PADDING;
        temp = temp->next;
    }

    SDL_Rect buttons_rect = {
        WINDOW_W - BORDER_PADDING * 8 - 3 * BORDER_ICON_H,
        0,
        BORDER_PADDING * 6 + 3 * BORDER_ICON_H,
        BORDER_HEIGHT};

    SDL_SetRenderDrawColor(renderer, MAIN_COLOR.r, MAIN_COLOR.g, MAIN_COLOR.b, MAIN_COLOR.a);
    SDL_RenderFillRect(renderer, &buttons_rect);

    SDL_Rect r1 = {
        WINDOW_W - BORDER_PADDING * 6 - 3 * BORDER_ICON_H,
        BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (borderIcons.r2)
        filledCircleRGBA(renderer, r1.x + BORDER_ICON_H / 2, BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, borderIcons.t2, nullptr, &r1);

    SDL_Rect r2 = {
        WINDOW_W - BORDER_PADDING * 4 - 2 * BORDER_ICON_H,
        BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
        BORDER_ICON_H,
        BORDER_ICON_H};
    if (borderIcons.r4)
        filledCircleRGBA(renderer, r2.x + BORDER_ICON_H / 2, BORDER_HEIGHT / 2, BORDER_ICON_H / 2 + 5, 71, 71, 71, 255);
    SDL_RenderCopy(renderer, borderIcons.t4, nullptr, &r2);
}
