#include "renderer/renderer.h"
#include "renderer/chrome.h"
#include "utils/dbj_config.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <stdio.h>
#include <string.h>

/* Status bar: a narrow left column (1/5 of the width) for heap use vs.
   capacity, a divider, then a wide right column (the remaining 4/5) for
   one message -- SPECULATOR_COPYRIGHT until something calls
   set_status_message, e.g. tabs.c warning that a page is slow to load.
   Red text once heap headroom (capacity - in use) drops under 1 MB,
   same red set_status_message uses for isWarning. */

static char statusMessage[160];
static bool statusMessageIsWarning;

constexpr Uint32 noticeMs = 4000;
static char notice[160];
static bool noticeIsWarning;
static Uint32 noticeTicks; /* when it was first shown */

void set_status_message(const char *message, bool isWarning)
{
    if (!message || !message[0])
    {
        statusMessage[0] = '\0';
        statusMessageIsWarning = false;
        return;
    }
    snprintf(statusMessage, sizeof statusMessage, "%s", message);
    statusMessageIsWarning = isWarning;
}

void show_status_notice(const char *message, bool isWarning)
{
    snprintf(notice, sizeof notice, "%s", message);
    noticeIsWarning = isWarning;
    noticeTicks = SDL_GetTicks();
}

bool status_notice_active(void)
{
    return notice[0] && SDL_GetTicks() - noticeTicks <= noticeMs;
}

static void draw_status_bar_text(const char *text, SDL_Color fg, SDL_Rect clip)
{
    if (!text[0])
        return;

    SDL_Renderer *renderer = renderer_instance()->renderer;

    dbj_ttf_lock();
    SDL_Surface *surface = TTF_RenderUTF8_Blended(chrome_font_regular, text, fg);
    dbj_ttf_unlock();
    if (!surface)
        return;
    defer { SDL_FreeSurface(surface); }

    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    if (!texture)
        return;
    defer { SDL_DestroyTexture(texture); }

    SDL_Rect textRect = {clip.x, clip.y, surface->w, surface->h};
    SDL_Rect srcRect = {0, 0, surface->w, surface->h};
    if (textRect.w > clip.w)
    {
        srcRect.w = clip.w;
        textRect.w = clip.w;
    }
    SDL_RenderCopy(renderer, texture, &srcRect, &textRect);
}

void draw_status_bar(void)
{
    if (!dbj_config.show_statusbar || !chrome_font_regular)
        return;

    SDL_Renderer *renderer = renderer_instance()->renderer;

    dbj_ttf_lock();
    int lineHeight = TTF_FontHeight(chrome_font_regular);
    dbj_ttf_unlock();
    int barHeight = lineHeight + 2 * BORDER_PADDING;

    SDL_Rect barRect = {0, WINDOW_H - barHeight, WINDOW_W, barHeight};
    SDL_SetRenderDrawColor(renderer, MAIN_COLOR.r, MAIN_COLOR.g, MAIN_COLOR.b, MAIN_COLOR.a);
    SDL_RenderFillRect(renderer, &barRect);

    int dividerX = barRect.w / 5;

    double capacityMb = (double)dbj_alloc_capacity_bytes() / (1024.0 * 1024.0);
    double usedMb = (double)dbj_alloc_used_bytes() / (1024.0 * 1024.0);
    bool lowHeadroom = (capacityMb - usedMb) < 1.0;
    SDL_Color warnFg = {220, 40, 40, 255};

    char memoryLabel[32];
    snprintf(memoryLabel, sizeof memoryLabel, "%.1f/%.1f", usedMb, capacityMb);
    SDL_Rect memoryClip = {
        2 * BORDER_PADDING,
        barRect.y + BORDER_PADDING,
        dividerX - 3 * BORDER_PADDING,
        lineHeight};
    draw_status_bar_text(memoryLabel, lowHeadroom ? warnFg : tab_fg, memoryClip);

    SDL_Rect dividerRect = {dividerX, barRect.y + BORDER_PADDING / 2, 2, barHeight - BORDER_PADDING};
    SDL_SetRenderDrawColor(renderer, ACCENT_COLOR.r, ACCENT_COLOR.g, ACCENT_COLOR.b, ACCENT_COLOR.a);
    SDL_RenderFillRect(renderer, &dividerRect);

    char copyrightMessage[160];
    snprintf(copyrightMessage, sizeof copyrightMessage, "\u00a9 %s", SPECULATOR_COPYRIGHT);
    if (notice[0] && !status_notice_active())
        notice[0] = '\0';
    const char *message = statusMessage[0] ? statusMessage : notice[0] ? notice : copyrightMessage;
    bool isWarning = statusMessage[0] ? statusMessageIsWarning : notice[0] && noticeIsWarning;
    SDL_Color messageFg = isWarning ? warnFg : tab_fg;
    SDL_Rect messageClip = {
        dividerX + 2 * BORDER_PADDING,
        barRect.y + BORDER_PADDING,
        barRect.w - dividerX - 3 * BORDER_PADDING,
        lineHeight};
    draw_status_bar_text(message, messageFg, messageClip);
}
