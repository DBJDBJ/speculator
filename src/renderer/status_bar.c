#include "renderer/renderer.h"
#include "renderer/chrome.h"
#include "utils/dbj_config.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <stdio.h>

/* First iteration: heap bytes in use vs. capacity, in MB, labelled with
   the active allocator's name (see architecture/feasible/allocator_choice.md).
   Red text once headroom (capacity - in use) drops under 1 MB. Everything
   else about this bar -- more fields, click targets -- is for later. */
void drawStatusBar(void)
{
    if (!dbj_config.show_statusbar || !poppins_regular)
        return;

    dbj_ttf_lock();
    int lineHeight = TTF_FontHeight(poppins_regular);
    dbj_ttf_unlock();
    int barHeight = lineHeight + 2 * BORDER_PADDING;

    SDL_Rect barRect = {0, WINDOW_H - barHeight, WINDOW_W, barHeight};
    SDL_SetRenderDrawColor(renderer, MAIN_COLOR.r, MAIN_COLOR.g, MAIN_COLOR.b, MAIN_COLOR.a);
    SDL_RenderFillRect(renderer, &barRect);

    double capacityMb = (double)dbj_alloc_capacity_bytes() / (1024.0 * 1024.0);
    double usedMb = (double)dbj_alloc_used_bytes() / (1024.0 * 1024.0);
    int lowHeadroom = (capacityMb - usedMb) < 1.0;

    char label[64];
    snprintf(label, sizeof label, "%s: %.1f / %.1f MB", dbj_alloc_name(), usedMb, capacityMb);

    SDL_Color fg = lowHeadroom ? (SDL_Color){220, 40, 40, 255} : tab_fg;
    dbj_ttf_lock();
    SDL_Surface *surface = TTF_RenderUTF8_Blended(poppins_regular, label, fg);
    dbj_ttf_unlock();
    if (!surface)
        return;
    defer { SDL_FreeSurface(surface); }

    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    if (!texture)
        return;
    defer { SDL_DestroyTexture(texture); }

    SDL_Rect textRect = {
        2 * BORDER_PADDING,
        barRect.y + BORDER_PADDING,
        surface->w,
        surface->h};
    SDL_RenderCopy(renderer, texture, nullptr, &textRect);
}
