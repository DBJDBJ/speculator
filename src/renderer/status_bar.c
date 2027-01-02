#include "renderer/renderer.h"
#include "renderer/chrome.h"
#include "renderer/statusbar.h"
#include "utils/dbj_config.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>
#include <dbj_log.h>

#include <stdio.h>
#include <string.h>
#include <pthread.h>

/* Status bar: a narrow left column (1/5 of the width) for heap use vs.
   capacity, computed fresh every frame from dbj_alloc (nothing to store
   for it here), a divider, then a wide right column (the remaining 4/5)
   for the message area -- see statusbar.h for status_bar_t's own shape
   and why it lives in a header. Red text once heap headroom (capacity -
   in use) drops under 1 MB, same red isWarning uses. */

constexpr Uint32 noticeMs = 4000;

status_bar_t *status_bar_instance(void)
{
#if DBJ_DEBUG_BUILD
    static pthread_t mainThread;
    static bool mainThreadSet = false;
    if (!mainThreadSet)
    {
        mainThread = pthread_self();
        mainThreadSet = true;
    }
    else if (!pthread_equal(pthread_self(), mainThread))
        DBJ_FATAL_LOG("%s: wrong thread", __func__);
#endif

    static status_bar_t instance;
    return &instance;
}

[[nodiscard]] static bool segment_active(const status_bar_segment_t *segment)
{
    return segment->text[0] && (!segment->expiresAtTicks || SDL_GetTicks() < segment->expiresAtTicks);
}

void set_status_message(const char *message, bool isWarning)
{
    status_bar_segment_t *segment = &status_bar_instance()->segments[0];
    if (!message || !message[0])
    {
        segment->text[0] = '\0';
        segment->isWarning = false;
        return;
    }
    snprintf(segment->text, sizeof segment->text, "%s", message);
    segment->isWarning = isWarning;
}

void show_status_notice(const char *message, bool isWarning)
{
    status_bar_segment_t *segment = &status_bar_instance()->segments[1];
    snprintf(segment->text, sizeof segment->text, "%s", message);
    segment->isWarning = isWarning;
    segment->expiresAtTicks = SDL_GetTicks() + noticeMs;
}

bool status_notice_active(void)
{
    return segment_active(&status_bar_instance()->segments[1]);
}

void set_status_prompt(const char *message)
{
    status_bar_segment_t *segment = &status_bar_instance()->segments[2];
    if (!message || !message[0])
    {
        segment->text[0] = '\0';
        return;
    }
    snprintf(segment->text, sizeof segment->text, "%s", message);
    segment->isWarning = false;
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

    status_bar_t *bar = status_bar_instance();
    status_bar_segment_t *prompt = &bar->segments[2];
    status_bar_segment_t *message = &bar->segments[0];
    status_bar_segment_t *notice = &bar->segments[1];
    if (notice->text[0] && !segment_active(notice))
        notice->text[0] = '\0';

    char copyrightMessage[160];
#if DBJ_DEBUG_BUILD
    snprintf(copyrightMessage, sizeof copyrightMessage, "\u00a9 %s    |  %s    |  DEBUG BUILD", SPECULATOR_COPYRIGHT, SPECULATOR_SEMVER_STR);
#else
    snprintf(copyrightMessage, sizeof copyrightMessage, "\u00a9 %s    |  %s", SPECULATOR_COPYRIGHT, SPECULATOR_SEMVER_STR);
#endif
    const char *text = prompt->text[0] ? prompt->text
        : message->text[0] ? message->text : notice->text[0] ? notice->text : copyrightMessage;
    bool isWarning = prompt->text[0] ? false
        : message->text[0] ? message->isWarning : notice->text[0] && notice->isWarning;
    SDL_Color messageFg = isWarning ? warnFg : tab_fg;
    SDL_Rect messageClip = {
        dividerX + 2 * BORDER_PADDING,
        barRect.y + BORDER_PADDING,
        barRect.w - dividerX - 3 * BORDER_PADDING,
        lineHeight};
    draw_status_bar_text(text, messageFg, messageClip);
}
